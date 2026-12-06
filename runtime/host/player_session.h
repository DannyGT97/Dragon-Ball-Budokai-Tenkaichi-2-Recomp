// A game run for a player rather than for a test: the settings file decides the window, the
// volumes and the controls; the in-game menu and fast forward are available. The game program
// (runtime/game/game_main.cpp) starts the runtime with BT2_PLAYER_SETTINGS set to the settings file;
// automated runs never set it.
#pragma once
#include <thread>
#include <sstream>
#include "host/live_flags.h"
#include "host/debug_log.h"
#include <memory>
#include <optional>
#ifdef _WIN32
#include "host/frame_pacer.h"
#include "host/overlay.h"
#include "host/press_latch.h"
#include "services/audio_mixer.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>

class PlayerSession {
public:
    static constexpr int launcher_exit_code=2; // The player chose "Quit to the launcher".
    static constexpr int title_exit_code=3;    // The player chose "Return to the title screen": the game program starts the game again.
    static constexpr int online_ended_exit_code=4; // The online session ended by itself (the other player left): its reason is in the log.
    Settings settings;
    // An online battle (BT2_NET): the game cannot run fast on one side only, so there is no fast forward; the in-game
    // menu is the online one (Resume, End online battle), during which `online_keep_alive` keeps the session going.
    // The controller counts while the window is in the background too (the players switch to a chat to exchange the
    // codes, and the battle starts meanwhile); the keyboard only while it has the focus.
    bool online=false;
    std::function<void()> online_keep_alive;

    // Ends the program with `code`: the normal exit, with a watchdog that ends it anyway when the exit hangs (the GPU threads
    // and the window are still working when the destructors run: "Return to the title screen" once froze the program there).
    [[noreturn]] static void leave(int code) {
        debug_log::event("The program ends with exit code "+std::to_string(code));
        debug_log::instance().flush();
        std::thread([code]{Sleep(4000);debug_log::event("The exit hung for 4 seconds; ended by force");debug_log::instance().flush();TerminateProcess(GetCurrentProcess(),UINT(code));}).detach();
        std::exit(code);
    }

    PlayerSession(std::string path,ViewerWindow& window,HostInput& input,AudioMixer& mixer,FramePacer* pacer)
        :path_(std::move(path)),window_(window),input_(input),mixer_(mixer),pacer_(pacer) {
        if(auto loaded=Settings::load(path_))settings=*loaded;else throw std::runtime_error("No settings file at "+path_);
        apply();
        // BT2_PAUSE_TEST=<field>:<milliseconds>[:<picture file>]: the in-game menu opens by itself at
        // that field, closes after that time and writes the last picture it drew (to reproduce what a
        // pause at a certain moment does, without a key press).
        // BT2_MENU_TEST=<field>:<milliseconds>: at that field the in-game menu is asked for as the player's key would (in a fight: the game
        // paused by Start, the menu with the game going on in its pause), and closed after that time (the game resumed by Start).
        if(const char* test=std::getenv("BT2_MENU_TEST")) {
            const std::string text(test);const auto colon=text.find(':');
            if(colon==std::string::npos)throw std::runtime_error("BT2_MENU_TEST is <field>:<milliseconds>");
            menu_test_field_=unsigned(std::stoul(text.substr(0,colon)));menu_test_ms_=unsigned(std::stoul(text.substr(colon+1)));
        }
        if(const char* test=std::getenv("BT2_PAUSE_TEST")) {
            const std::string text(test);const auto first=text.find(':'),second=text.find(':',first+1);
            if(first==std::string::npos)throw std::runtime_error("BT2_PAUSE_TEST is <field>:<milliseconds>[:<picture file>]");
            pause_test_field_=unsigned(std::stoul(text.substr(0,first)));pause_test_ms_=unsigned(std::stoul(text.substr(first+1,second==std::string::npos?second:second-first-1)));
            if(second!=std::string::npos)pause_test_picture_=text.substr(second+1);
        }
    }
    bool fastForward() const {return fast_;}
    // A setting changed by the port's page in the game's pause menu: applied (and saved) as the settings menu does.
    void change(const std::function<void(Settings&)>& edit) {edit(settings);apply();}
    // The picture under the in-game menu when it opens; without it, the last picture given to shown().
    // Set when pictures are shown on the GPU, which then reads the last one back only for the menu.
    std::function<DisplayFrame()> picture_source;
    // Called with true as the in-game menu opens and false as it closes: the window keeps the picture under it (the scene behind
    // the game's pause box when there is one) whatever the renderer draws meanwhile.
    std::function<void(bool)> menu_picture_held;

    // Once per field: the controller state for the game. Opens the in-game menu when its combination
    // is pressed (the game stands still meanwhile) and follows the fast forward key and button.
    PadInput padInput() {
        if(const auto live=liveOverlayField())return *live;
        if(pause_test_field_ && ++fields_==pause_test_field_) {
            DisplayFrame drawn;
            takePicture();
            if(online)runOnlineOverlay(window_,input_,picture_,online_keep_alive,pause_test_ms_);
            else {
                if(menu_picture_held)menu_picture_held(true);
                runOverlay(settings,path_,window_,input_,picture_,[this]{apply();},pause_test_ms_,&drawn);
                if(menu_picture_held)menu_picture_held(false);
            }
            if(!pause_test_picture_.empty() && drawn.width)writePpm(pause_test_picture_,drawn);
            std::fprintf(stderr,"Pause test: menu shown at field %u over a picture of %u x %u\n",fields_,picture_.width,picture_.height);
        }
        const bool focused=window_.focused();
        // BT2_MENU_TEST: counted and opened whatever has the focus (test runs keep the window off the screen, unfocused).
        const bool menu_test=menu_test_field_ && ++menu_test_fields_==menu_test_field_;
        if(!focused && !online && !menu_test) {fast_switch_.stop();setFast(false);return {};}
        const auto players=assignPlayers(input_.gamepads());
        const auto& pad=players.one;
        const bool keyboard=focused && !(settings.second_controller && players.keyboard_two); // The keyboard plays port 2 then.
        // The port's pages in the game's pause menu (probe/pause_settings.h): while one is open the presses of Cross, Left and Right
        // are the page's (kept from the game), noted here as edges.
        const bool page_open=!online && live_flags::pause_page_active.load();
        {
            const std::uint16_t now=mapInput(settings.mapping,masked(pad),[keyboard](std::uint8_t key){return keyboard && HostInput::keyDown(key);}).pressed&page_keys;
            const std::uint16_t fresh=std::uint16_t(now&~page_keys_before_);
            page_keys_before_=now;
            if(page_open && fresh)live_flags::page_edges|=unsigned((fresh&(1u<<14)?1u:0u)|(fresh&(1u<<7)?2u:0u)|(fresh&(1u<<5)?4u:0u));
        }
        const bool overlay_asked=!online && live_flags::open_overlay.exchange(false);
        if(menu_test || overlay_asked || trigger_.update(pad,focused && HostInput::keyDown(VK_ESCAPE),settings.overlay_start_select)) {
            if(online) {openOnlineMenu();return {};}
            setFast(false);
            // With the game in its own pause (opened from its "Settings" line, or the game paused already), the menu runs while the game goes
            // on behind it: its music plays on (the user, 2026-12-05). In a fight or the open world the game is paused first by a press of
            // Start, and resumed by another when the menu closes. Elsewhere (menus, films) it stands still as before.
            if(native_pause_open && native_pause_open()) {openLiveOverlay(overlay_asked,false);return {};}
            if(in_gameplay && in_gameplay() && native_pause_open) {pausing_=1;return {};}
            // The in-game menu over the game's picture, the whole screen (the user, 2026-12-05): the game stands still meanwhile.
            debug_log::event(overlay_asked?"The in-game menu opened from the pause menu":"The in-game menu opened");
            takePicture();
            if(menu_picture_held)menu_picture_held(true);
            debug_log::instance().menuOpen(true);
            const auto result=runOverlay(settings,path_,window_,input_,picture_,[this]{apply();});
            if(menu_picture_held)menu_picture_held(false);
            debug_log::instance().menuOpen(false);
            debug_log::event("The in-game menu closed");
            if(result!=OverlayResult::Resume)leave(result==OverlayResult::Launcher?launcher_exit_code:result==OverlayResult::Title?title_exit_code:0);
            trigger_.swallow();swallow_=true;
            return {};
        }
        const bool fast_button=settings.fast_forward_button<GamepadState::Count && pad.connected && pad.held(GamepadState::Button(settings.fast_forward_button));
        if(!online)setFast(fast_switch_.update((settings.fast_forward_key && HostInput::keyDown(std::uint8_t(settings.fast_forward_key))) || fast_button,settings.fast_forward_toggle));
        auto mapped=mapInput(settings.mapping,masked(pad),[keyboard](std::uint8_t key){return keyboard && HostInput::keyDown(key);});
        // Presses since the last field, sampled between fields, kept for the game for two fields at least (press_latch.h).
        input_.sampleBetweenFields(std::vector<std::uint8_t>(settings.mapping.keys.begin(),settings.mapping.keys.end()));
        const auto seen=input_.takeSeen();
        GamepadState seen_pad=pad;
        if(!seen.pads.empty())seen_pad.buttons|=seen.pads.front();
        const auto seen_mapped=mapInput(settings.mapping,masked(seen_pad),[keyboard,&seen](std::uint8_t key){return keyboard && key && seen.keys[key];});
        mapped.pressed=latch_.field(mapped.pressed,std::uint16_t(seen_mapped.pressed|mapped.pressed));
        // What was held when the menu closed (the button that confirmed Resume) reaches the game only after its release.
        if(page_open)mapped.pressed&=std::uint16_t(~page_keys);
        if(swallow_) {if(mapped.pressed)mapped.pressed=0;else swallow_=false;}
        if(debug_log::enabled())countInput(pad,seen.pads.empty()?0u:seen.pads.front(),mapped.pressed);
        return mapped;
    }
    // Whether the game stands in its own pause now, and whether it is in a fight or the open world (probe/entry_probe.cpp): the in-game
    // menu then runs with the game going on (LiveOverlay).
    std::function<bool()> native_pause_open,in_gameplay;
    // The live in-game menu, a field at a time: pausing the game first (Start held two fields, then waiting for its pause to open, a
    // second at most, else the menu stands the game still as before), the menu while it is open (no input to the game), and Start again
    // to resume when the port paused it. Empty when none of it is going on.
    std::optional<PadInput> liveOverlayField() {
        constexpr std::uint16_t start=1u<<3;
        if(resume_presses_) {--resume_presses_;PadInput p;if(resume_presses_>=2)p.pressed=start;return p;} // Two fields pressed, two released.
        if(pausing_) {
            ++pausing_;
            if(pausing_<=3) {PadInput p;p.pressed=start;return p;}
            if(native_pause_open && native_pause_open()) {pausing_=0;openLiveOverlay(false,true);return PadInput{};}
            if(pausing_<64)return PadInput{};
            pausing_=0; // The game did not pause: the menu as before, the game standing still.
            debug_log::event("The game did not pause for the in-game menu; the game stands still under it instead");
            takePicture();
            if(menu_picture_held)menu_picture_held(true);
            debug_log::instance().menuOpen(true);
            const auto result=runOverlay(settings,path_,window_,input_,picture_,[this]{apply();});
            if(menu_picture_held)menu_picture_held(false);
            debug_log::instance().menuOpen(false);
            debug_log::event("The in-game menu closed");
            if(result!=OverlayResult::Resume)leave(result==OverlayResult::Launcher?launcher_exit_code:result==OverlayResult::Title?title_exit_code:0);
            trigger_.swallow();swallow_=true;
            return PadInput{};
        }
        if(!live_)return std::nullopt;
        if(live_->step())return PadInput{};
        const auto result=live_->result();const bool closed=live_->windowClosed();
        live_.reset();
        window_.setMenuOverGame(false);live_flags::menu_open=false;
        if(menu_picture_held)menu_picture_held(false);
        debug_log::instance().menuOpen(false);
        debug_log::event("The in-game menu closed");
        if(closed)leave(0);
        if(result!=OverlayResult::Resume)leave(result==OverlayResult::Launcher?launcher_exit_code:result==OverlayResult::Title?title_exit_code:0);
        trigger_.swallow();swallow_=true;
        if(paused_by_port_)resume_presses_=4;
        paused_by_port_=false;
        return PadInput{};
    }
    void openLiveOverlay(bool from_pause_menu,bool paused_by_port) {
        debug_log::event(std::string(from_pause_menu?"The in-game menu opened from the pause menu":"The in-game menu opened")+(paused_by_port?" (the game paused for it)":"")+"; the game goes on in its pause");
        takePicture();
        if(menu_picture_held)menu_picture_held(true);
        debug_log::instance().menuOpen(true);
        window_.setMenuOverGame(true);live_flags::menu_open=true;
        paused_by_port_=paused_by_port;
        live_=std::make_unique<LiveOverlay>(settings,path_,window_,input_,picture_,[this]{apply();},menu_test_ms_);
    }
    std::unique_ptr<LiveOverlay> live_;unsigned pausing_=0,resume_presses_=0;bool paused_by_port_=false;
    unsigned menu_test_field_=0,menu_test_fields_=0,menu_test_ms_=0; // BT2_MENU_TEST.
    // An online battle's menu (Resume, End online battle); ending it returns to the launcher, the other player told.
    void openOnlineMenu() {
        takePicture();
        if(runOnlineOverlay(window_,input_,picture_,online_keep_alive)!=OverlayResult::Resume)leave(launcher_exit_code);
        trigger_.swallow();swallow_=true;
    }
    // While an online game waits for the other player (no field is played, so padInput is not asked): the menu's
    // combination opens the online menu there too. Before, a player whose opponent had paused could do nothing until
    // they resumed (the user, 2026-11-12: pausing online froze the game and would not unpause).
    void menuWhileWaiting() {
        const auto players=assignPlayers(input_.gamepads());
        if(trigger_.update(players.one,window_.focused() && HostInput::keyDown(VK_ESCAPE),settings.overlay_start_select))openOnlineMenu();
    }
    // Once per field with "Player 2 controller" (asked before padInput): port 2's controller state, the second
    // gamepad's or, with one gamepad, the keyboard's (assignPlayers). The in-game menu and fast forward stay player 1's.
    PadInput pad2Input() {
        if(live_ || pausing_ || resume_presses_)return {}; // The live in-game menu: the game gets no input.
        if(!window_.focused())return {};
        const auto players=assignPlayers(input_.gamepads());
        if(players.keyboard_two)return mapInput(settings.mapping,GamepadState{},&HostInput::keyDown);
        return mapInput(settings.mapping,players.two,[](std::uint8_t){return false;});
    }
    // Each picture shown: counted for the frame rate display; a picture given here is kept for the
    // in-game menu's background (when there is no picture_source).
    unsigned long long last_presented_=0;
    void shown(const DisplayFrame* frame=nullptr) {
        if(frame && !picture_source)picture_=*frame;
        ++pictures_;
        const auto now=std::chrono::steady_clock::now();
        const double seconds=std::chrono::duration<double>(now-window_start_).count();
        if(seconds>=0.5) {
            // The pictures that really went out to the display, when the presenter counts them (a picture handed over and then
            // replaced by a newer one is not shown); else those handed over.
            const auto presented=window_.presentedCount();
            const double rate=presented>=last_presented_ && last_presented_>0?double(presented-last_presented_)/seconds:pictures_/seconds;
            last_presented_=presented;
            char text[48];std::snprintf(text,sizeof text,"%.1f fps%s",rate,fast_?"  >>":"");
            frame_rate_=settings.show_frame_rate || fast_?text:"";
            debug_log::instance().shownRate(rate);
            window_.setStatus(statusLine());
            pictures_=0;window_start_=now;
        }
    }
    // An online battle's line beside the frame rate (the connection, or a wait for the other player); `now`: shown at
    // once over the last picture, for a game that stands still meanwhile.
    // Keeps the window answering while the game stands still (the online session's end).
    void pumpWindow() {window_.pump();Sleep(10);}
    void onlineStatus(std::string text,bool now) {
        if(text==online_status_ && !now)return;
        online_status_=std::move(text);
        if(now)window_.showStatusNow(statusLine());else window_.setStatus(statusLine());
    }

private:
    std::string path_;ViewerWindow& window_;HostInput& input_;AudioMixer& mixer_;FramePacer* pacer_;
    OverlayTrigger trigger_;FastForward fast_switch_;bool fast_=false,swallow_=false;std::uint16_t page_keys_before_=0;
    static constexpr std::uint16_t page_keys=(1u<<14)|(1u<<7)|(1u<<5); // Cross, Left, Right (PadScript bits).
    PressLatch latch_;
    unsigned pause_test_field_=0,pause_test_ms_=0,fields_=0;std::string pause_test_picture_;
    std::string frame_rate_,online_status_;
    std::string statusLine() const {return frame_rate_.empty() || online_status_.empty()?frame_rate_+online_status_:frame_rate_+"   "+online_status_;}
    std::string settings_text_; // The settings as of the last apply(), for the debug log.
    DisplayFrame picture_;unsigned pictures_=0;std::chrono::steady_clock::time_point window_start_=std::chrono::steady_clock::now();

    // The debug log's input.csv: once a second, how many times each face button went down as the controller reports it between two
    // fields (the host's view), as the pad's state at the start of a field shows it, and as the game was given it. A mashing
    // that the game does not count shows as a gap between these columns.
    void countInput(const GamepadState& pad,std::uint32_t between,std::uint16_t given) {
        static constexpr GamepadState::Button face[4]={GamepadState::South,GamepadState::East,GamepadState::West,GamepadState::North}; // Cross, Circle, Square, Triangle.
        static constexpr unsigned ps2_bit[4]={14,13,15,12};
        for(unsigned n=0;n<4;++n) {
            const bool down=pad.connected && pad.held(face[n]);
            if(down && !input_down_[n])++field_edges_[n];
            input_down_[n]=down;
            if(between>>unsigned(face[n])&1)++between_edges_[n];
            const bool delivered=given>>ps2_bit[n]&1;
            if(delivered && !given_down_[n])++given_edges_[n];
            given_down_[n]=delivered;
        }
        if(++input_fields_<60)return;
        char row[200];
        std::snprintf(row,sizeof row,"%.0f,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",double(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count()),
                      between_edges_[0],between_edges_[2],field_edges_[0],field_edges_[2],given_edges_[0],given_edges_[2],between_edges_[1],between_edges_[3],given_edges_[1],given_edges_[3],pad.connected?1u:0u,
                      unsigned(settings.struggle_buttons));
        debug_log::instance().input(row);
        input_fields_=0;for(unsigned n=0;n<4;++n)field_edges_[n]=between_edges_[n]=given_edges_[n]=0;
    }
    unsigned input_fields_=0,field_edges_[4]{},between_edges_[4]{},given_edges_[4]{};bool input_down_[4]{},given_down_[4]{};
    void takePicture() {if(picture_source)picture_=picture_source();}
    void apply() {
        setUiFont(settings.ui_font);
        if(debug_log::enabled()) { // What the player changed, line by line, for the debug log.
            const std::string now_text=settings.text();
            std::istringstream before(settings_text_),after(now_text);std::string a,b;
            std::vector<std::string> old_lines,new_lines;
            while(std::getline(before,a))old_lines.push_back(a);
            while(std::getline(after,b))new_lines.push_back(b);
            for(std::size_t n=0;n<new_lines.size();++n)
                if(settings_text_.empty()?false:(n>=old_lines.size() || old_lines[n]!=new_lines[n]))
                    debug_log::event("Setting changed: "+(n<old_lines.size()?old_lines[n]:std::string("(new)"))+"  ->  "+new_lines[n]);
            settings_text_=now_text;
        }
        // What the renderer and the presenter read while the game runs (host/live_flags.h), and the places that cannot.
        live_flags::distance_blur=settings.light_depth_of_field && settings.distance_blur==100?25:int(settings.distance_blur);
        live_flags::outline=settings.hd_outline?1:0;
        live_flags::variable_refresh=(settings.variable_refresh || !settings.vsync)?1:0; // V-sync off presents at once, as variable refresh does.
        live_flags::low_input_lag=settings.low_input_lag?1:0;
        live_flags::super_sampling=settings.super_sampling;
        live_flags::sixty_fps=settings.frame_rate_target>=60?1:0;
        live_flags::pictures_between=std::max(1u,settings.frame_rate_target/30-1);
        live_flags::struggle_power=int(settings.struggle_power);
        live_flags::smooth_filter=settings.smooth_filter?1:0;
        live_flags::edge_filter=int(settings.edge_filter);
        live_flags::sharp_stage_blur=settings.sharp_stage_blur?1:0;
        if(live_flags::changed)live_flags::changed();
        window_.setScaling(settings.integer_scaling?ViewerWindow::Scaling::Integer:ViewerWindow::Scaling::Stretch);
        window_.setDisplay(settings.display);
        window_.setLayout(settings.window_scale,settings.fullscreen,settings.window_width,settings.window_height);
        mixer_.master_percent=settings.master_volume;mixer_.music_percent=settings.music_volume;mixer_.speech_percent=settings.voice_volume;mixer_.extra_percent=settings.effects_volume;
        if(!settings.show_frame_rate && !fast_){frame_rate_.clear();window_.setStatus(statusLine());}
    }
    void setFast(bool on) {
        if(on==fast_)return;
        fast_=on;if(pacer_)pacer_->free_run=on;
        if(!on && !settings.show_frame_rate){frame_rate_.clear();window_.setStatus(statusLine());} // The fast forward mark goes at once.
    }
    // The fast forward button does not reach the game.
    GamepadState masked(GamepadState pad) const {
        if(settings.fast_forward_button<GamepadState::Count)pad.buttons&=~(1u<<settings.fast_forward_button);
        return pad;
    }
};
#endif
