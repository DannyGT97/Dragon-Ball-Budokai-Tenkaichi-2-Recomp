// "Unlock everything": the card's save replaced by the complete one, the player's own kept and put back (host/complete_save.h).
#include "host/complete_save.h"
#include <cstdlib>
#include <iostream>

namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"Complete save check failed: "<<what<<'\n';std::exit(1);}}
void put(const std::filesystem::path& path,const std::string& content) {
    std::filesystem::create_directories(path.parent_path());std::ofstream(path,std::ios::binary)<<content;
}
std::string get(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};
}
}

int main() {
    const auto root=std::filesystem::temp_directory_path()/"bt2-complete-save-tests";
    std::filesystem::remove_all(root);
    const GameFolders folders(root);
    Settings settings;settings.memory_card="Card 1";
    const std::string name=complete_save::save_folder;
    put(complete_save::source(folders)/name/name,"COMPLETE");
    put(complete_save::source(folders)/name/"icon.sys","ICON");
    // No card chosen, then a card without a save.
    check(complete_save::unlock(folders,settings).find("No memory card")==0,"no card folder");
    std::filesystem::create_directories(folders.saves/"Card 1");
    check(complete_save::unlock(folders,settings).find("Everything unlocked")==0,"a card without a save");
    check(get(folders.saves/"Card 1"/name/name)=="COMPLETE" && get(folders.saves/"Card 1"/name/"icon.sys")=="ICON","the complete save is on the card");
    check(complete_save::unlock(folders,settings).find("already")!=std::string::npos,"the second press changes nothing");
    check(complete_save::restore(folders,settings).find("no kept save")!=std::string::npos,"nothing of the player's was kept (the card had none)");
    // The player's own save: kept, replaced, put back.
    put(folders.saves/"Card 1"/name/name,"MINE");
    check(complete_save::unlock(folders,settings).find("kept in")!=std::string::npos,"the player's save is kept");
    check(get(folders.saves/"Card 1"/name/name)=="COMPLETE","replaced");
    check(complete_save::unlock(folders,settings).find("already")!=std::string::npos,"the complete save is not kept as the player's");
    check(complete_save::restore(folders,settings).find("is back")!=std::string::npos,"restored");
    check(get(folders.saves/"Card 1"/name/name)=="MINE","the player's save is back");
    std::filesystem::remove_all(root);
    std::cout<<"Complete save checks passed\n";
}
