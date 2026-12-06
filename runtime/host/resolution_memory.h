// The internal resolution each frame rate target settled at (probe/entry_probe.cpp, "Degrade"), kept between sessions in a small
// file (user/auto-resolution next to the settings): a fight then starts at it instead of stepping down from the chosen one, each step
// a stall (the user, 2026-12-05: "nada más entrar al escenario hay un bajón tremendo hasta que pasan unos segundos"). One line per
// chosen sample count and target: `<samples> <pictures between> <samples used> [1]`, the 1 when a step up from it did not hold (not
// tried again). A missing or unreadable file is no memory.
#pragma once
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace resolution_memory {

// The samples used for each target (index 1 to 3: the pictures between two of the game's), 0 where none is known, and whether a step
// up from them did not hold, for the chosen sample count `samples`.
struct Known {std::array<unsigned,4> caps{};std::array<bool,4> held{};};
inline Known load(const std::filesystem::path& file,unsigned samples) {
    Known known;
    std::ifstream in(file);std::string line;
    while(std::getline(in,line)) {
        std::istringstream fields(line);unsigned chosen=0,target=0,used=0,fixed=0;
        if(!(fields>>chosen>>target>>used) || chosen!=samples || target<1 || target>3 || used<1 || used>chosen)continue;
        known.caps[target]=used;known.held[target]=(fields>>fixed) && fixed==1;
    }
    return known;
}

// Writes `known` for `samples`, keeping the lines of other sample counts.
inline void save(const std::filesystem::path& file,unsigned samples,const Known& known) {
    std::vector<std::string> kept;
    {
        std::ifstream in(file);std::string line;
        while(std::getline(in,line)) {
            std::istringstream fields(line);unsigned chosen=0;
            if(fields>>chosen && chosen!=samples)kept.push_back(line);
        }
    }
    std::ofstream out(file,std::ios::trunc);
    for(const auto& line:kept)out<<line<<'\n';
    for(unsigned target=1;target<=3;++target)if(known.caps[target])out<<samples<<' '<<target<<' '<<known.caps[target]<<(known.held[target]?" 1":"")<<'\n';
}

}
