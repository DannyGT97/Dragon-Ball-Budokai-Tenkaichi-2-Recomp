// "Unlock everything" (Settings > Cheats): the memory card's save of the game is replaced by a save completed to 100% that the program
// finds in data/complete-save (a folder as a card holds it: made from a downloaded .xps or .cbs save with tools/saves/import_save.py; it
// is a local file, not part of the repository). The player's own save is first copied to user/save-backups/<card>/<date and time>/ and
// "Restore my save" puts the latest copy back, so nothing of theirs is lost. The game must not be running (it holds the card).
#pragma once
#include "host/game_folders.h"
#include "host/settings.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace complete_save {
namespace fs=std::filesystem;
inline const char* save_folder="BASLUS-21441DBZT2"; // The game's save on a card: this folder, its file of the same name holds the progress.

inline fs::path source(const GameFolders& folders) {return folders.data/"complete-save";}
inline fs::path backups(const GameFolders& folders) {return folders.data.parent_path()/"user"/"save-backups";}

inline std::vector<char> bytes(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};
}
// Whether the card's save holds the same progress as the complete one.
inline bool isComplete(const fs::path& card_save,const fs::path& complete) {
    std::error_code error;
    if(!fs::is_regular_file(card_save/save_folder,error))return false;
    return bytes(card_save/save_folder)==bytes(complete/save_folder);
}
inline fs::path copyTo(const fs::path& save,const fs::path& where) {
    std::error_code error;fs::create_directories(where.parent_path(),error);
    fs::remove_all(where,error);
    fs::copy(save,where,fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    return where;
}
inline std::string stamp() {
    const std::time_t t=std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());std::tm local{};localtime_s(&local,&t);
    char text[40];std::strftime(text,sizeof text,"%Y-%m-%d_%H-%M-%S",&local);return text;
}
inline std::string cardName(const Settings& settings) {return settings.memory_card.empty()?"card":settings.memory_card;}

// The save on the card put in the backups (unless it is the complete one: that is no one's progress to keep).
inline std::string backupCurrent(const GameFolders& folders,const Settings& settings,const fs::path& card) {
    std::error_code error;
    const fs::path current=card/save_folder;
    if(!fs::is_directory(current,error) || isComplete(current,source(folders)/save_folder))return {};
    const auto where=backups(folders)/cardName(settings)/stamp()/save_folder;
    copyTo(current,where);
    return where.parent_path().string();
}

// Replaces the card's save with the complete one. Returns a line for the player.
inline std::string unlock(const GameFolders& folders,const Settings& settings) {
    try {
        const auto card=folders.card(settings);
        if(card.empty())return "No memory card chosen: pick one in Game files.";
        const auto complete=source(folders)/save_folder;
        std::error_code error;
        if(!fs::is_directory(complete,error))return "The complete save is not there: data/complete-save/"+std::string(save_folder)+" is missing.";
        if(isComplete(card/save_folder,complete))return "Everything is already unlocked on this card.";
        const auto kept=backupCurrent(folders,settings,card);
        copyTo(complete,card/save_folder);
        return kept.empty()?"Everything unlocked. The card had no save of the game.":"Everything unlocked. Your save was kept in "+kept+".";
    } catch(const std::exception& error) {return std::string("Could not unlock: ")+error.what();}
}

// Puts the latest kept save back (the progress made since is kept as a backup in its turn).
inline std::string restore(const GameFolders& folders,const Settings& settings) {
    try {
        const auto card=folders.card(settings);
        if(card.empty())return "No memory card chosen: pick one in Game files.";
        const auto root=backups(folders)/cardName(settings);
        std::vector<fs::path> kept;std::error_code error;
        for(auto it=fs::directory_iterator(root,error);!error && it!=fs::directory_iterator();it.increment(error))
            if(it->is_directory() && fs::is_directory(it->path()/save_folder,error))kept.push_back(it->path());
        if(kept.empty())return "There is no kept save of yours for this card.";
        std::sort(kept.begin(),kept.end());
        const auto latest=kept.back();
        backupCurrent(folders,settings,card);
        copyTo(latest/save_folder,card/save_folder);
        return "Your save of "+latest.filename().string()+" is back.";
    } catch(const std::exception& error) {return std::string("Could not restore: ")+error.what();}
}
}
