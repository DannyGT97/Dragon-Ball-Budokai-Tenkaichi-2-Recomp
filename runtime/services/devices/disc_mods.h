// Mods (docs/plans/mods/MODS_PLAN.md): files of mod folders that replace or add files of the game's disc, without changing the
// image. Each such file gets its own range of sectors past the disc's end: the name lookup (DiscMetadata::lookup) answers that
// place and the mod file's size, and reads in that range come from the mod file (disc_image::read). Set once at the start from
// BT2_MODS=<folder>;<folder> (later folders win for a file several have); executables are left out (the game's code is recompiled
// from the retail disc).
//
// Entries of an AFS archive: a mod's folder named as the archive (`DATA/ZS2US_2.AFS/`) holds files named by the entry's index
// (`2170_progress_chara_param.dat`: the digits up to the first non-digit). Such a file replaces that entry; one ending in `.patch`
// changes bytes of it (lines `<offset> <byte> <byte> ...`, offsets decimal or 0x-hex, bytes hex, `#` starts a comment), applied after
// any replacement, in the mods' order, so several mods may patch one entry. The archive the game reads is then a new one: the
// disc's (or a mod's whole) archive with the changed entries placed after its end and its table pointing at them.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace disc_mods {
// A piece of a mod file's bytes: from a file (`source`; none: the disc image) at `from`, or held in memory (`bytes`).
struct Segment {
    std::uint64_t begin=0,length=0;  // Its place in the mod file.
    std::optional<std::filesystem::path> source;std::uint64_t from=0;
    std::shared_ptr<const std::vector<std::uint8_t>> bytes;
};
struct File {
    std::filesystem::path source; // The mod's file (none for a rebuilt archive).
    std::uint32_t lba=0;          // Its first sector, past the disc's end.
    std::uint32_t size=0;
    std::string mod;               // The mod folder's name (the last one, for a rebuilt archive).
    std::vector<Segment> segments; // Where its bytes come from, in order.
};
// Reads `size` bytes at `from` of `file` (none: the disc image) into `out`.
using Reader=std::function<void(const std::filesystem::path* file,std::uint64_t from,std::uint64_t size,std::uint8_t* out)>;

// A disc path as the game writes it ("\DATA\ZS2US_1.AFS;1") or as a mod holds it ("DATA/ZS2US_1.AFS"): upper case, '/' between
// parts, no leading separator, no version.
inline std::string key(std::string path) {
    if(const auto semicolon=path.find(';');semicolon!=std::string::npos)path.erase(semicolon);
    std::replace(path.begin(),path.end(),'\\','/');
    while(!path.empty() && path.front()=='/')path.erase(path.begin());
    for(auto& c:path)c=char(std::toupper(static_cast<unsigned char>(c)));
    return path;
}

// The byte changes of a `.patch` file; none (and `error` set) for a line it cannot read.
inline std::optional<std::vector<std::pair<std::uint64_t,std::vector<std::uint8_t>>>> parsePatch(std::istream& in,std::string& error) {
    std::vector<std::pair<std::uint64_t,std::vector<std::uint8_t>>> out;
    std::string line;unsigned number=0;
    while(std::getline(in,line)) {
        ++number;
        if(const auto hash=line.find('#');hash!=std::string::npos)line.erase(hash);
        std::istringstream words(line);std::string word;std::vector<std::string> list;
        while(words>>word)list.push_back(word);
        if(list.empty())continue;
        try {
            std::size_t used=0;const auto offset=std::stoull(list[0],&used,0);
            if(used!=list[0].size() || list.size()<2)throw std::invalid_argument("");
            std::vector<std::uint8_t> bytes;
            for(std::size_t n=1;n<list.size();++n) {
                const auto value=std::stoul(list[n],&used,16);
                if(used!=list[n].size() || value>255)throw std::invalid_argument("");
                bytes.push_back(std::uint8_t(value));
            }
            out.emplace_back(offset,std::move(bytes));
        } catch(const std::exception&) {error="line "+std::to_string(number)+" is not \"<offset> <hex byte> ...\"";return std::nullopt;}
    }
    return out;
}

class Overlay {
public:
    // The files of `folders` (in order) placed from sector `first_free` on (the disc image's size in sectors, rounded up); `log` gets a
    // line per mod and per file left out.
    void load(const std::vector<std::filesystem::path>& folders,std::uint64_t disc_bytes,std::vector<std::string>* log=nullptr) {
        std::lock_guard guard(lock_);
        files_.clear();edits_.clear();
        std::map<std::string,File> chosen;
        for(const auto& folder:folders) {
            std::error_code error;
            if(!std::filesystem::is_directory(folder,error)) {if(log)log->push_back("Mod folder missing: "+folder.string());continue;}
            const std::string mod=folder.filename().string();
            unsigned count=0;
            // In name order, so that a mod's patches of one entry apply in a known order.
            std::vector<std::filesystem::path> paths;
            for(auto it=std::filesystem::recursive_directory_iterator(folder,error);it!=std::filesystem::recursive_directory_iterator();it.increment(error)) {
                if(error)break;
                if(it->is_regular_file())paths.push_back(it->path());
            }
            std::sort(paths.begin(),paths.end());
            for(const auto& path:paths) {
                const auto relative=std::filesystem::relative(path,folder,error).generic_string();
                if(error || relative.empty())continue;
                const std::string name=key(relative);
                if(name=="MOD.TXT")continue;
                if(name=="SLUS_214.41" || name.ends_with(".ELF") || name.ends_with(".IRX")) {
                    if(log)log->push_back("Mod "+mod+": "+name+" left out (the game's code is recompiled from the retail disc; a mod's code cannot apply)");
                    continue;
                }
                const auto bytes=std::filesystem::file_size(path,error);
                if(error || bytes>0xFFFFFFFFull) {if(log)log->push_back("Mod "+mod+": "+name+" left out (unreadable or over 4 GB)");continue;}
                // An archive's entry: <archive>.AFS/<index>...
                if(const auto slash=name.find_last_of('/');slash!=std::string::npos && name.substr(0,slash).ends_with(".AFS")
                        && std::isdigit(static_cast<unsigned char>(name[slash+1]))) {
                    const std::string archive=name.substr(0,slash);
                    const auto index=std::uint32_t(std::stoul(name.substr(slash+1)));
                    if(name.ends_with(".PATCH")) {
                        std::ifstream in(path);std::string why;
                        const auto changes=parsePatch(in,why);
                        if(!changes) {if(log)log->push_back("Mod "+mod+": "+name+" left out ("+why+")");continue;}
                        auto& edit=edits_[archive][index];
                        for(const auto& change:*changes)edit.patches.push_back(change);
                        edit.mods=mod;
                    } else {auto& edit=edits_[archive][index];edit.replacement=path;edit.mods=mod;}
                    ++count;
                    continue;
                }
                chosen[name]=File{path,0,std::uint32_t(bytes),mod,{Segment{0,bytes,path,0,nullptr}}};++count;
            }
            if(log)log->push_back("Mod "+mod+": "+std::to_string(count)+" files");
        }
        // Places past the disc's end, each file on its own range (aligned to 16 sectors).
        next_=(disc_bytes+2047)/2048;
        first_=(chosen.empty() && edits_.empty())?0:next_;
        for(auto& [name,file]:chosen) {
            place(file);
            if(log)log->push_back("  "+name+" from "+file.mod+": "+std::to_string(file.size)+" bytes at sector "+std::to_string(file.lba));
            files_[name]=file;
        }
        for(const auto& [archive,entries]:edits_)
            if(log)log->push_back("  "+archive+": "+std::to_string(entries.size())+" entries changed (the archive is rebuilt when the game looks it up)");
    }
    bool empty() const {std::lock_guard guard(lock_);return files_.empty() && edits_.empty();}
    // Whether mods change entries of the archive `path`.
    bool changesEntries(const std::string& path) const {std::lock_guard guard(lock_);return edits_.count(key(path))!=0;}
    // The mod file standing for a disc path, if any.
    std::optional<File> find(const std::string& path) const {
        std::lock_guard guard(lock_);
        const auto at=files_.find(key(path));
        if(at==files_.end())return std::nullopt;
        return at->second;
    }
    // The archive `path` with the mods' entries (once; later calls answer the same): its base is a mod's whole archive if one has it,
    // else the disc's at byte `image_offset` (`image_size` bytes). None if there is no base or it is not an AFS archive (logged).
    std::optional<File> archive(const std::string& path,std::uint64_t image_offset,std::uint64_t image_size,const Reader& read,std::vector<std::string>* log=nullptr) {
        std::lock_guard guard(lock_);
        const std::string name=key(path);
        const auto edits=edits_.find(name);
        if(edits==edits_.end())return std::nullopt;
        if(built_.count(name)) {const auto at=files_.find(name);if(at==files_.end())return std::nullopt;return at->second;}
        built_.insert(name);
        // The base: where its bytes are and how many.
        std::optional<std::filesystem::path> source;std::uint64_t base_from=image_offset,base_size=image_size;
        if(const auto whole=files_.find(name);whole!=files_.end()) {source=whole->second.source;base_from=0;base_size=whole->second.size;}
        const auto note=[&](const std::string& line){if(log)log->push_back(line);};
        const auto base=[&](std::uint64_t at,std::uint64_t size,std::uint8_t* out){read(source?&*source:nullptr,base_from+at,size,out);};
        if(base_size<16) {note("Mod archive "+name+": not on the disc, its entries left out");return std::nullopt;}
        std::uint8_t head[8];base(0,8,head);
        std::uint32_t count=0;std::memcpy(&count,head+4,4);
        if(std::memcmp(head,"AFS\0",4) || !count || 8ull+8ull*(count+1)>base_size) {note("Mod archive "+name+": not an AFS archive, its entries left out");return std::nullopt;}
        std::vector<std::uint8_t> table(8ull*count);base(8,table.size(),table.data());
        std::uint32_t first=0xFFFFFFFFu;
        for(std::uint32_t n=0;n<count;++n){std::uint32_t at;std::memcpy(&at,table.data()+8*n,4);if(at)first=std::min(first,at);}
        if(first==0xFFFFFFFFu || first<8ull+8ull*count || first>base_size) {note("Mod archive "+name+": its table is not as expected, its entries left out");return std::nullopt;}
        auto header=std::make_shared<std::vector<std::uint8_t>>(first);base(0,first,header->data());
        const auto entry=[&](std::uint32_t index){std::uint32_t at,size;std::memcpy(&at,header->data()+8+8ull*index,4);std::memcpy(&size,header->data()+12+8ull*index,4);return std::pair<std::uint64_t,std::uint64_t>(at,size);};
        const auto set=[&](std::uint64_t index,std::uint64_t at,std::uint64_t size){const auto a=std::uint32_t(at),b=std::uint32_t(size);std::memcpy(header->data()+8+8*index,&a,4);std::memcpy(header->data()+12+8*index,&b,4);};
        const auto align=[](std::uint64_t value){return (value+2047)/2048*2048;};
        // The changed entries' bytes.
        std::map<std::uint32_t,Segment> changed;
        for(const auto& [index,edit]:edits->second) {
            if(index>=count) {note("Mod "+edit.mods+": "+name+" entry "+std::to_string(index)+" left out (the archive has "+std::to_string(count)+")");continue;}
            const auto [at,size]=entry(index);
            Segment piece{0,0,std::nullopt,0,nullptr};
            if(edit.replacement && edit.patches.empty()) {
                std::error_code error;const auto bytes=std::filesystem::file_size(*edit.replacement,error);
                if(error) {note("Mod "+edit.mods+": "+edit.replacement->string()+" unreadable, left out");continue;}
                piece.length=bytes;piece.source=edit.replacement;
            } else {
                auto bytes=std::make_shared<std::vector<std::uint8_t>>();
                if(edit.replacement) {
                    std::ifstream in(*edit.replacement,std::ios::binary);
                    bytes->assign(std::istreambuf_iterator<char>(in),{});
                } else {
                    if(at+size>base_size) {note("Mod archive "+name+": entry "+std::to_string(index)+" outside the archive, left out");continue;}
                    bytes->resize(size);base(at,size,bytes->data());
                }
                for(const auto& [offset,change]:edit.patches) {
                    if(offset+change.size()>bytes->size()) {note("Mod archive "+name+": a patch at "+std::to_string(offset)+" past entry "+std::to_string(index)+"'s end, left out");continue;}
                    std::copy(change.begin(),change.end(),bytes->begin()+std::ptrdiff_t(offset));
                }
                piece.length=bytes->size();piece.bytes=std::move(bytes);
            }
            changed[index]=piece;
            note("  "+name+" entry "+std::to_string(index)+" from "+edit.mods+": "+std::to_string(piece.length)+" bytes"+(edit.patches.empty()?"":" (patched)"));
        }
        // The new layout: the entries one after another in their order, each from a 2048-byte boundary, then the names table. The
        // game's CRI file system finds an entry by adding up the sizes of those before it, not by the table's offsets (2026-12-06: a
        // patched entry placed after the archive's end was read where it had been); the disc's archives are laid out so.
        std::uint32_t names_at=0,names_size=0;std::memcpy(&names_at,header->data()+8+8ull*count,4);std::memcpy(&names_size,header->data()+12+8ull*count,4);
        File file;file.mod=edits->second.rbegin()->second.mods;
        file.segments.push_back(Segment{0,first,std::nullopt,0,header});
        std::uint64_t at=first;
        for(std::uint32_t n=0;n<count;) {
            if(const auto found=changed.find(n);found!=changed.end()) {
                Segment piece=found->second;piece.begin=at;set(n,at,piece.length);
                file.segments.push_back(piece);at=align(at+piece.length);++n;continue;
            }
            // A run of unchanged entries lying one after another in the base: one piece.
            const std::uint64_t run_from=entry(n).first;std::uint64_t run_length=0;std::uint32_t m=n;
            while(m<count && !changed.count(m)) {
                const auto [o,size]=entry(m);
                if(o!=run_from+run_length || o+size>base_size)break;
                set(m,at+run_length,size);run_length+=align(size);++m;
            }
            if(m==n) {note("Mod archive "+name+": entry "+std::to_string(n)+" is not where the one before it ends; its entries left out");return std::nullopt;}
            file.segments.push_back(Segment{at,run_length,source,base_from+run_from,nullptr});
            at+=run_length;n=m;
        }
        if(names_at && names_size && std::uint64_t(names_at)+names_size<=base_size) {
            file.segments.push_back(Segment{at,names_size,source,base_from+names_at,nullptr});
            const auto a=std::uint32_t(at);std::memcpy(header->data()+8+8ull*count,&a,4);
            at=align(at+names_size);
        }
        if(at>0xFFFFFFFFull) {note("Mod archive "+name+": over 4 GB with the mods' entries; they are left out");return std::nullopt;}
        file.size=std::uint32_t(at);
        place(file);
        files_[name]=file;
        return file;
    }
    // Reads `size` bytes at byte `offset` of the virtual disc into `out` when they lie in a mod file's range (the rest of its last
    // sector reads as zeros); false for the disc image's own bytes.
    bool read(std::uint64_t offset,std::uint64_t size,std::uint8_t* out,const Reader& read_from) const {
        File file;
        {
            std::lock_guard guard(lock_);
            if(!first_ || offset<first_*2048)return false;
            const File* found=nullptr;
            for(const auto& [name,candidate]:files_) {
                const std::uint64_t begin=std::uint64_t(candidate.lba)*2048,end=begin+(std::uint64_t(candidate.size)+2047)/2048*2048;
                if(offset>=begin && offset+size<=end){found=&candidate;break;}
            }
            if(!found)return false;
            file=*found;
        }
        std::fill(out,out+size,std::uint8_t(0));
        const std::uint64_t from=offset-std::uint64_t(file.lba)*2048;
        for(const auto& segment:file.segments) {
            const std::uint64_t a=std::max(from,segment.begin),b=std::min(from+size,segment.begin+segment.length);
            if(a>=b)continue;
            std::uint8_t* to=out+(a-from);
            if(segment.bytes)std::memcpy(to,segment.bytes->data()+(a-segment.begin),b-a);
            else read_from(segment.source?&*segment.source:nullptr,segment.from+(a-segment.begin),b-a,to);
        }
        return true;
    }
private:
    struct Edit {std::optional<std::filesystem::path> replacement;std::vector<std::pair<std::uint64_t,std::vector<std::uint8_t>>> patches;std::string mods;};
    void place(File& file) {
        next_=(next_+15)/16*16;
        file.lba=std::uint32_t(next_);
        next_+=(std::uint64_t(file.size)+2047)/2048;
    }
    mutable std::mutex lock_;
    std::map<std::string,File> files_;
    std::map<std::string,std::map<std::uint32_t,Edit>> edits_;
    std::set<std::string> built_;
    std::uint64_t first_=0,next_=0;
};

inline Overlay& overlay() {static Overlay o;return o;}

// BT2_MODS=<folder>;<folder> (absolute paths), loaded once for the disc image `disc` (its size places the mods' files after it).
inline void loadFromEnvironment(const std::string& disc,std::vector<std::string>* log=nullptr) {
    static std::once_flag once;
    std::call_once(once,[&] {
        const char* list=std::getenv("BT2_MODS");
        if(!list || !*list)return;
        std::vector<std::filesystem::path> folders;
        std::string text=list;
        for(std::size_t at=0;at<=text.size();) {
            const auto end=std::min(text.find(';',at),text.size());
            if(end>at)folders.push_back(std::filesystem::path(text.substr(at,end-at)));
            at=end+1;
        }
        std::error_code error;const auto bytes=std::filesystem::file_size(disc,error);
        std::vector<std::string> lines;
        if(!error)overlay().load(folders,bytes,&lines);
        for(const auto& line:lines) {std::cerr<<line<<std::endl;if(log)log->push_back(line);} // run.log
    });
}
}
