#include "services/devices/disc_sectors.h"
#include "ee/bpe.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cstring>
#include <algorithm>

// Mods (services/devices/disc_mods.h): files of mod folders answer the disc's names and are read past the disc's end.
namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"Disc mods check failed: "<<what<<'\n';std::exit(1);}}
void write(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path,std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));
}
}

int main() {
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/"bt2-disc-mods-test";fs::remove_all(root);
    const auto disc=root/"disc.iso";
    write(disc,std::vector<std::uint8_t>(10*2048,0x11)); // Ten sectors of the disc.
    std::vector<std::uint8_t> first(5000),second(3000),added(100,0x7E);
    for(std::size_t n=0;n<first.size();++n)first[n]=std::uint8_t(n*7);
    for(std::size_t n=0;n<second.size();++n)second[n]=std::uint8_t(n*13+1);
    write(root/"one/DATA/A.BIN",first);write(root/"one/SLUS_214.41",{1,2,3});write(root/"one/DATA/NEW.BIN",added);
    write(root/"two/DATA/A.BIN",second);
    std::vector<std::string> log;
    disc_mods::overlay().load({root/"one",root/"two"},fs::file_size(disc),&log);
    const auto a=disc_mods::overlay().find("\\DATA\\A.BIN;1");
    check(a && a->mod=="two" && a->size==second.size(),"the later mod wins for a file both have");
    check(a->lba>=10 && a->lba%16==0,"its place is past the disc's end, aligned");
    check(!disc_mods::overlay().find("SLUS_214.41"),"the executable is left out");
    bool noted=false;for(const auto& line:log)if(line.find("SLUS_214.41 left out")!=std::string::npos)noted=true;
    check(noted,"and the log says so");
    const auto added_file=disc_mods::overlay().find("data/new.bin");
    check(added_file && added_file->size==added.size(),"a file the disc lacks is found by name, any case");
    const auto bytes=read_iso_sectors(disc.string(),a->lba,2);
    check(std::equal(second.begin(),second.end(),bytes.begin()),"the mod's bytes come back from its place");
    check(std::all_of(bytes.begin()+second.size(),bytes.end(),[](std::uint8_t b){return b==0;}),"zeros after the file's end in its last sector");
    const auto own=read_iso_sectors(disc.string(),2,1);
    check(std::all_of(own.begin(),own.end(),[](std::uint8_t b){return b==0x11;}),"the disc's own sectors as before");
    const auto other=read_iso_sectors(disc.string(),added_file->lba,1);
    check(std::equal(added.begin(),added.end(),other.begin()),"the added file reads back");
    // An archive's entries: one replaced, one patched by two mods (in their order), one past the archive's count left out.
    {
        // AFS with 3 entries at 2048, 4096, 6144 (100, 50, 10 bytes), on a disc at sector 4.
        std::vector<std::uint8_t> afs(8192,0);
        const auto put=[&](std::size_t at,std::uint32_t v){std::memcpy(afs.data()+at,&v,4);};
        std::memcpy(afs.data(),"AFS\0",4);put(4,3);
        const std::uint32_t places[3][2]={{2048,100},{4096,50},{6144,10}};
        for(int n=0;n<3;++n){put(8+8*n,places[n][0]);put(12+8*n,places[n][1]);
            for(std::uint32_t k=0;k<places[n][1];++k)afs[places[n][0]+k]=std::uint8_t(0x40+n);}
        std::vector<std::uint8_t> image(4*2048,0x11);image.insert(image.end(),afs.begin(),afs.end());
        const auto disc2=root/"disc2.iso";write(disc2,image);
        write(root/"three/DATA/X.AFS/0_first.bin",std::vector<std::uint8_t>(3000,0x99));
        std::ofstream(root/"three/DATA/X.AFS/1_second.patch")<<"# a comment\n2 aa bb\n0x10 cc\n";
        write(root/"four/DATA/X.AFS/7.bin",{1});
        std::ofstream(root/"four/DATA/X.AFS/1.patch")<<"3 dd\n";
        std::ofstream(root/"four/DATA/X.AFS/2.patch")<<"not a patch\n";
        std::vector<std::string> notes;
        disc_mods::overlay().load({root/"three",root/"four"},fs::file_size(disc2),&notes);
        check(disc_mods::overlay().changesEntries("\\DATA\\X.AFS;1"),"the archive's entries are changed");
        bool bad_patch=false;for(const auto& line:notes)if(line.find("2.PATCH left out")!=std::string::npos)bad_patch=true;
        check(bad_patch,"a patch it cannot read is left out and logged");
        const auto reader=[&](const fs::path* file,std::uint64_t from,std::uint64_t n,std::uint8_t* to){
            disc_image::readFile(file?file->string():disc2.string(),from,n,to);};
        const auto x=disc_mods::overlay().archive("\\DATA\\X.AFS;1",4*2048,afs.size(),reader,&notes);
        check(x && x->size>afs.size(),"the archive is rebuilt, longer");
        bool skipped=false;for(const auto& line:notes)if(line.find("entry 7 left out")!=std::string::npos)skipped=true;
        check(skipped,"an entry past the count is left out");
        const auto rebuilt=read_iso_sectors(disc2.string(),x->lba,(x->size+2047)/2048);
        std::uint32_t at[3],size[3];
        for(int n=0;n<3;++n){std::memcpy(&at[n],rebuilt.data()+8+8*n,4);std::memcpy(&size[n],rebuilt.data()+12+8*n,4);}
        check(size[0]==3000 && at[0]==2048 && std::all_of(rebuilt.begin()+at[0],rebuilt.begin()+at[0]+3000,[](std::uint8_t b){return b==0x99;}),"the replaced entry, longer, in its place");
        check(size[1]==50 && rebuilt[at[1]]==0x41 && rebuilt[at[1]+2]==0xAA && rebuilt[at[1]+3]==0xDD && rebuilt[at[1]+16]==0xCC,"the patched entry, both mods' changes");
        check(at[1]==6144 && at[2]==8192 && size[2]==10 && rebuilt[8192]==0x42,"the entries after it moved on, one after another");
        check(disc_mods::overlay().find("data/x.afs")->lba==x->lba,"the lookup finds the rebuilt archive");
    }
    {
        // Byte pair encoding (ee/bpe.h): codes 0 to 127 and 129 on stand for themselves, 128 for "AB"; the block 128 'C' is "ABC".
        const std::vector<std::uint8_t> packed{3,0,0,0,8,0,0,0,0xFF,0x41,0x42,0xFE,0x00,0x02,0x80,0x43};
        const auto expanded=bpe::expand(packed);
        check(expanded && *expanded==std::vector<std::uint8_t>{'A','B','C'},"a byte pair file expands");
        auto wrong=packed;wrong[0]=4;
        check(!bpe::expand(wrong),"a size that does not agree is refused");
    }
    disc_mods::overlay().load({},fs::file_size(disc));
    fs::remove_all(root);
    std::cout<<"Disc mods checks passed\n";
    return 0;
}
