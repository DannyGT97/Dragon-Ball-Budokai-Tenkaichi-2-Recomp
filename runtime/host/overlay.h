// The in-game menu (docs/plans/launcher/LAUNCHER_PLAN.md, Overlay): shown over the dimmed game
// picture while the game stands still. Changes take effect and are saved at once.
#pragma once
#ifdef _WIN32
#include "host/menu_host.h"
#include <chrono>
#include <mutex>
#include <thread>

enum class OverlayResult {Resume,Title,Launcher,Quit};

// `applied` runs after every change, after the settings were saved. `close_after_ms` and `last_drawn`
// serve the pause test: the menu closes by itself and hands back the last picture it drew.
inline OverlayResult runOverlay(Settings& settings,const std::string& settings_path,ViewerWindow& window,HostInput& input,
                                const DisplayFrame& picture,const std::function<void()>& applied,unsigned close_after_ms=0,DisplayFrame* last_drawn=nullptr);

// An online battle's menu: both games stand still while it is open (`keep_alive`, run every 100 ms, keeps the session
// going and throws when it ends), and it only resumes or ends the battle; Launcher: end it (the other player is told).
inline OverlayResult runOnlineOverlay(ViewerWindow& window,HostInput& input,const DisplayFrame& picture,const std::function<void()>& keep_alive,unsigned close_after_ms=0) {
    MenuHost host(window,input);host.close_after_ms=close_after_ms; // The pause test closes it by itself.
    OverlayResult result=OverlayResult::Resume;
    MenuScreen main;main.title="Paused (online battle)";
    main.entries.push_back(menuAction("Resume",[&]{host.finished=true;},"The other player's game waits meanwhile."));
    main.entries.push_back(menuAction("End online battle",[&] {
        MenuScreen screen;screen.title="End the online battle?";
        screen.entries.push_back(menuAction("No, go back",[&host]{host.menu.close();}));
        screen.entries.push_back(menuAction("Yes",[&host,&result]{result=OverlayResult::Launcher;host.finished=true;},"The other player is told, and you return to the launcher."));
        host.menu.open(std::move(screen));
    },"Leaves the battle and returns to the launcher; the other player is told."));
    host.menu.open(std::move(main));
    host.menu.on_leave_root=[&]{host.finished=true;}; // Back resumes.
    host.every(100,keep_alive);
    if(!host.run("BT2 Recomp - paused",&picture))return OverlayResult::Launcher; // The window closed: leave the battle.
    return result;
}

// The in-game menu's first screen and what it leads to (the settings with tabs, the confirmations); `result` is set by the
// entries that end the game, and `host.finished` by the ones that close the menu.
inline void openOverlayMenu(MenuHost& host,Settings& settings,const std::function<void()>& changed,OverlayResult& result) {
    const auto confirmed=[&host,&result](const char* title,OverlayResult chosen) {
        MenuScreen screen;screen.title=title;
        screen.entries.push_back(menuAction("No, go back",[&host]{host.menu.close();}));
        screen.entries.push_back(menuAction("Yes",[&host,&result,chosen]{result=chosen;host.finished=true;},"Progress that the game has not saved is lost."));
        host.menu.open(std::move(screen));
    };
    // The menu is the settings with tabs (menu_screens::settingsTabs) from the start; the ways out of the game are its last tab,
    // "Exit" (L1 from Video reaches it). Back (Triangle, Escape) resumes the game: no "Resume" line (the user, 2026-12-05).
    std::vector<MenuEntry> exits;
    exits.push_back(menuAction("Return to the title screen",[=]{confirmed("Return to the title screen?",OverlayResult::Title);},"Starts the game again; the logos and films pass in fast forward."));
    exits.push_back(menuAction("Quit to the launcher",[=]{confirmed("Quit to the launcher?",OverlayResult::Launcher);},"Progress the game has not saved is lost."));
    exits.push_back(menuAction("Quit game",[=]{confirmed("Quit the game?",OverlayResult::Quit);},"Progress the game has not saved is lost."));
    MenuScreen main=menu_screens::settingsTabs(host,settings,changed,{},{},std::move(exits));
    host.menu.open(std::move(main));
    host.menu.on_leave_root=[&host]{host.finished=true;}; // Back resumes.
}

// The in-game menu while the game goes on behind it, standing in its own pause (the user, 2026-12-05: as the game's pause, its music
// plays on): made once, then stepped once a field by the player's session (host/player_session.h) until step() is false.
class LiveOverlay {
public:
    // `close_after_ms`: the menu closes by itself after that time (a test; 0: never).
    LiveOverlay(Settings& settings,std::string settings_path,ViewerWindow& window,HostInput& input,DisplayFrame picture,std::function<void()> applied,unsigned close_after_ms=0)
        :host_(window,input),settings_(settings),path_(std::move(settings_path)),applied_(std::move(applied)),picture_(std::move(picture)) {
        host_.close_after_ms=close_after_ms;
        changed_=[this]{settings_.save(path_);applied_();};
        openOverlayMenu(host_,settings_,changed_,result_);
        host_.begin();
        // Drawing the menu over the game takes about 40 ms (host/menu_host.h, overLayer): on a thread of its own, so the game's thread
        // keeps its 60 fields a second (and the music its pace). The menu's state is the lock's: the game's thread takes the presses only
        // when the drawing is not at it. The menu is drawn again only when what it shows changed (a press, a setting) or once a second:
        // drawn all the time it held the lock 42 ms in 52 and most presses waited (the user, 2026-12-05: the settings lag).
        if(host_.window().gpuPresented() && picture_.width)drawer_=std::thread([this]{draw();});
    }
    ~LiveOverlay() {
        {std::lock_guard guard(lock_);stop_=true;}
        if(drawer_.joinable())drawer_.join();
    }
    bool step() {
        if(!drawer_.joinable())return host_.step("BT2 Recomp - paused",&picture_);
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard.owns_lock()) {host_.window().pump();return !host_.window().closed();}
        done_=!host_.stepInput();
        // What the menu shows: its screen, tab and line, the settings, a key being waited for.
        std::string shown=std::to_string(host_.menu.depth())+(host_.typing()?"t":"")+"|"+settings_.text();
        if(!host_.menu.empty()) {const auto& screen=host_.menu.screen();shown+=","+std::to_string(screen.tab)+","+std::to_string(screen.highlighted)+","+screen.title;}
        if(shown!=shown_) {shown_=shown;++version_;}
        return !done_;
    }
    OverlayResult result() const {return result_;}
    bool windowClosed() {return host_.window().closed();}
private:
    void draw() {
        const auto start=std::chrono::steady_clock::now();
        auto drawn_at=start-std::chrono::seconds(10);unsigned drawn_version=~0u,drawn_width=0,drawn_height=0;
        for(;;) {
            DisplayFrame layer;unsigned width=0,height=0;
            {
                std::lock_guard guard(lock_);
                if(stop_ || done_)return;
                auto [w,h]=host_.window().clientSize();
                while(h>1200) {w/=2;h/=2;}
                width=w;height=h;
                const auto now=std::chrono::steady_clock::now();
                if(width && height && (version_!=drawn_version || width!=drawn_width || height!=drawn_height || now-drawn_at>=std::chrono::seconds(1))) {
                    layer=host_.overLayer(width,height,std::chrono::duration<double>(now-start).count(),picture_);
                    drawn_version=version_;drawn_width=width;drawn_height=height;drawn_at=now;
                }
            }
            if(layer.width)host_.window().presentOver(layer,picture_.width,picture_.height,"BT2 Recomp - paused",true);
            Sleep(5);
        }
    }
    std::thread drawer_;std::mutex lock_;bool stop_=false,done_=false;unsigned version_=0;std::string shown_; // version_: the menu's shown state changed (step).
    MenuHost host_;Settings& settings_;std::string path_;std::function<void()> applied_,changed_;DisplayFrame picture_;OverlayResult result_=OverlayResult::Resume;
};

inline OverlayResult runOverlay(Settings& settings,const std::string& settings_path,ViewerWindow& window,HostInput& input,
                                const DisplayFrame& picture,const std::function<void()>& applied,unsigned close_after_ms,DisplayFrame* last_drawn) {
    MenuHost host(window,input);host.close_after_ms=close_after_ms;
    OverlayResult result=OverlayResult::Resume;
    const std::function<void()> changed=[&] {settings.save(settings_path);applied();};
    openOverlayMenu(host,settings,changed,result);
    const bool open=host.run("BT2 Recomp - paused",&picture);
    if(last_drawn)*last_drawn=host.last_drawn;
    if(!open)return OverlayResult::Quit;
    return result;
}

#endif
