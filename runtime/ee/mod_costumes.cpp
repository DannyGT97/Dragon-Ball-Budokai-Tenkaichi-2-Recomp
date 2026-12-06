#include "ee/mod_costumes.h"
#include "ee/ee_runtime.h"
#include "ee/native_functions.h"
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <iostream>
#include <map>
#include <sstream>
#include <string>

namespace {
// The count of costumes a fighter offers (a0 the fighter, v0 the count): 2 plus a save flag each, at most the record's count.
constexpr std::uint32_t function_address=0x24B6C8,function_size=0x64;
constexpr std::uint64_t function_hash=0xEFDA986D63E95153ull;
std::map<std::uint32_t,std::uint32_t> totals; // Fighter -> costumes, from the mods' costumes.txt (the later mod wins).
PS2Runtime::RecompiledFunction generated=nullptr,generated_loader=nullptr;
// The fight's loader of its fighters' files (main executable 0x104CC0): each side's costume pack is `fighter * 9 + costume - 1` (entry
// 0xACBB + that) in the structure at gp - 0x4750, +0x2AC and +0x47C (0x1D0 a side). Logged when a side's changes, so a failing fight
// names its fighters and costumes.
constexpr std::uint32_t loader_address=0x104CC0,loader_size=0x19C,loader_struct_gp=0x4750,loader_side=0x2AC,loader_side_size=0x1D0;
constexpr std::uint64_t loader_hash=0x1A34F3183B14622Aull;

void read() {
    totals.clear();
    const char* list=std::getenv("BT2_MODS");
    if(!list)return;
    const std::string text=list;
    for(std::size_t at=0;at<=text.size();) {
        const auto end=std::min(text.find(';',at),text.size());
        const std::filesystem::path folder=text.substr(at,end-at);at=end+1;
        if(folder.empty())continue;
        std::ifstream file(folder/"costumes.txt");std::string line;
        while(std::getline(file,line)) {
            std::istringstream words(line);std::uint32_t fighter,costumes;
            if(words>>fighter>>costumes && fighter<152 && costumes>=1 && costumes<=6)totals[fighter]=costumes;
        }
    }
}

void count(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    const std::uint32_t fighter=std::uint32_t(ctx->r[4].low);
    generated(rdram,ctx,base);
    if(const auto found=totals.find(fighter);found!=totals.end()) {
        static std::map<std::uint32_t,std::uint32_t> told; // Each fighter's first answer, in the log.
        if(told.emplace(fighter,found->second).second)std::cerr<<"Mod costumes: fighter "<<fighter<<" offers "<<found->second<<" costumes (the game's answer: "<<ctx->r[2].low<<")"<<std::endl;
        ctx->r[2].low=found->second;
    }
}

void loader(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    generated_loader(rdram,ctx,base);
    auto& rt=*static_cast<EeRuntime*>(base);
    const auto ram=rt.memory();
    auto word=[&](std::uint32_t address)->std::uint32_t {
        address&=0x1FFFFFF;std::uint32_t value=0;
        if(std::uint64_t(address)+4<=ram.size())std::memcpy(&value,ram.data()+address,4);
        return value;
    };
    const std::uint32_t structure=word(std::uint32_t(ctx->r[28].low)-loader_struct_gp);
    if(!structure)return;
    static std::uint32_t last[2]{~0u,~0u};
    for(std::uint32_t side=0;side<2;++side) {
        const std::uint32_t pack=word(structure+loader_side+side*loader_side_size);
        if(pack<140*9 && pack!=last[side]) {
            last[side]=pack;
            std::cerr<<"Fight: side "<<side<<" loads fighter "<<pack/9<<", costume "<<pack%9+1<<" (pack entry "<<pack+0xACBB<<")"<<std::endl;
        }
    }
}
}

namespace mod_costumes {
bool modsAddCostumes() {read();return !totals.empty();}

bool install(EeRuntime& runtime) {
    const auto ram=runtime.memory();
    if(ram.size()<std::uint64_t(function_address)+function_size)return false;
    const auto found=nativeCodeHash(ram.subspan(function_address,function_size));
    if(!function_hash)std::cerr<<"Mod costumes: code hash 0x"<<std::hex<<found<<std::dec<<std::endl;
    if(function_hash && found!=function_hash)return false;
    read();
    generated=runtime.replaceFunction(function_address,count);
    if(ram.size()>=std::uint64_t(loader_address)+loader_size) {
        const auto seen=nativeCodeHash(ram.subspan(loader_address,loader_size));
        if(!loader_hash)std::cerr<<"Mod costumes: fight loader code hash 0x"<<std::hex<<seen<<std::dec<<std::endl;
        if(!loader_hash || seen==loader_hash)generated_loader=runtime.replaceFunction(loader_address,loader);
    }
    std::cerr<<"Mod costumes: "<<totals.size()<<" fighters with costumes added by mods"<<std::endl;
    return true;
}
}
