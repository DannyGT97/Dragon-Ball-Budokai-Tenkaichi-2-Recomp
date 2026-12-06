// Runs a menu in the window: reads the keyboard and the gamepad, feeds the menu model, draws it and
// shows it, until an entry ends it or the window is closed. Also waits for "the next key or button"
// when an entry assigns one. Shared by the launcher and the in-game menu, with the settings screens
// both of them show (docs/plans/launcher/LAUNCHER_PLAN.md).
#pragma once
#ifdef _WIN32
#include "host/clipboard.h"
#include "host/complete_save.h"
#include "host/game_folders.h"
#include "host/host_input.h"
#include "host/menu_input.h"
#include "host/menu_model.h"
#include "host/menu_renderer.h"
#include "host/settings.h"
#include "host/viewer_window.h"
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>

class MenuHost {
public:
    struct Captured {unsigned key=0;unsigned button=GamepadState::Count;}; // One of the two is set.
    Menu menu;
    bool finished=false; // Set by an entry to end `run`.
    // For the pause test (BT2_PAUSE_TEST): `run` ends by itself after this many milliseconds, and the
    // last picture it drew is kept.
    unsigned close_after_ms=0;DisplayFrame last_drawn;

    MenuHost(ViewerWindow& window,HostInput& input):window_(window),input_(input) {
        renderer_.place_backdrop=[&window](int client_width,int client_height,int width,int height) {
            const auto at=window.pictureAt(unsigned(client_width),unsigned(client_height),unsigned(width),unsigned(height));
            return std::array<int,4>{at.x,at.y,at.width,at.height};
        };
    }
    ViewerWindow& window() {return window_;}
    // Runs `action` once the press being handled is done: for an entry that replaces its own screen.
    void later(std::function<void()> action) {later_=std::move(action);}
    // Runs what `later` holds now, as `run` does after a press (for tests that press without `run`).
    void settle() {if(later_) {const auto action=std::move(later_);later_=nullptr;action();}}
    // The logo on the first screen (host/logo_image.h).
    void setLogo(const std::filesystem::path& path) {renderer_.setLogo(path);}
    // Whether a disc is in: the first screen shows it spinning (host/menu_renderer.h).
    void setDiscPresent(std::function<bool()> present) {renderer_.setDiscPresent(std::move(present));}
    // The current screen as a layer over the game's picture: drawn over black (its colour, premultiplied) and over white; per pixel
    // the coverage is 1 - (white - black). The picture under it is the renderer's (ViewerWindow::presentOver).
    DisplayFrame overLayer(unsigned width,unsigned height,double seconds,const DisplayFrame& backdrop) {
        renderer_.matte=0;auto black=renderer_.draw(menu.screen(),width,height,seconds,menu.depth()==1,prompt_,&backdrop);
        renderer_.matte=255;const auto white=renderer_.draw(menu.screen(),width,height,seconds,menu.depth()==1,prompt_,&backdrop);
        renderer_.matte=-1;
        for(std::size_t i=0;i<black.bgra.size() && i<white.bgra.size();++i) {
            const std::uint32_t b=black.bgra[i],w=white.bgra[i];
            int seen=0; // How much of the backdrop shows, summed over the three channels.
            for(int shift=0;shift<24;shift+=8)seen+=std::max(0,int((w>>shift)&255)-int((b>>shift)&255));
            const std::uint32_t coverage=std::uint32_t(std::clamp(255-seen/3,0,255));
            black.bgra[i]=(b&0x00FFFFFFu)|(coverage<<24);
        }
        return black;
    }
    bool presentOver(double seconds,unsigned width,unsigned height,const DisplayFrame& backdrop,const std::string& title) {
        return window_.presentOver(overLayer(width,height,seconds,backdrop),backdrop.width,backdrop.height,title);
    }
    // The current screen drawn at a size, as `run` would show it (for tests and pictures).
    DisplayFrame picture(unsigned width,unsigned height,double seconds,const DisplayFrame* backdrop=nullptr) {return renderer_.draw(menu.screen(),width,height,seconds,menu.depth()==1,prompt_,backdrop);}
    // Runs `action` every `ms` milliseconds while the menu runs (the launcher reads its folders again).
    void every(unsigned ms,std::function<void()> action) {tick_ms_=ms;tick_=std::move(action);}

    // The next key or gamepad button pressed goes to `done`; Escape cancels.
    void capture(std::string prompt,std::function<void(Captured)> done) {prompt_=std::move(prompt);capture_=std::move(done);snapshot();}
    // Typed text: the keyboard's characters among `allowed` (digits, lower-case letters, '.' and '-' can be), at most
    // `length` of them, starting from `text`; Backspace removes one, Enter gives the text to `done`, Escape cancels.
    bool typing() const {return bool(typing_.done);}
    // Ends the typing as Enter would, with `text` as typed (tests, which press no keys).
    void typed(std::string text) {
        const auto done=std::move(typing_.done);typing_={};prompt_.clear();
        if(done)done(std::move(text));
    }
    void type(std::string prompt,std::string text,std::string allowed,std::size_t length,std::function<void(std::string)> done) {
        typing_={std::move(prompt),std::move(text),std::move(allowed),length,std::move(done)};
        prompt_=typing_.prompt+": "+typing_.text+"_";snapshot();
    }

    // Returns false when the window was closed.
    bool run(const std::string& title,const DisplayFrame* backdrop=nullptr) {
        begin();
        while(step(title,backdrop))Sleep(15);
        return !window_.closed();
    }
    // `run` in steps, for a menu shown while the game goes on behind it (player_session.h: the game stands in its own pause and its
    // music plays on): begin once, then step as often as wanted; false once the menu is done (finished, closed, or the window closed).
    void begin() {
        run_start_=std::chrono::steady_clock::now();
        now_=0;steps_.swallow(held(),now_);finished=false;
    }
    bool step(const std::string& title,const DisplayFrame* backdrop=nullptr) {
        const auto ms=[this]{return std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-run_start_).count());};
        if(!stepInput())return false;
        // Drawn at the window's size, halved while that is larger than a screen needs.
        auto [width,height]=window_.clientSize();
        while(height>1200) {width/=2;height/=2;}
        const double seconds=double(ms())/1000.0;
        if(backdrop && backdrop->width && window_.gpuPresented()) {
            // Over the renderer's own picture on the GPU, so what a setting changes there shows at once (the edge filter): the
            // menu drawn over black and over white gives its colour (premultiplied) and its coverage.
            if(presentOver(seconds,width,height,*backdrop,title)) {
                if(close_after_ms)last_drawn=renderer_.draw(menu.screen(),width,height,seconds,menu.depth()==1,prompt_,backdrop);
                return true;
            }
        }
        auto drawn=renderer_.draw(menu.screen(),width,height,seconds,menu.depth()==1,prompt_,backdrop);
        if(close_after_ms)last_drawn=drawn;
        window_.present(drawn,title);
        return true;
    }

    // A step's input alone (the window's messages, the presses): false once the menu is done. The live in-game menu draws on a
    // thread of its own (host/overlay.h), as drawing it over the game takes about 40 ms.
    bool stepInput() {
        if(finished || menu.empty())return false;
        now_=std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-run_start_).count());
        if(close_after_ms && now_>=close_after_ms)return false;
        window_.pump();
        if(window_.closed())return false;
        inputStep();
        return !finished && !menu.empty();
    }
    // The menu's input for one step (what `run` does each round before it draws): the presses of this moment go to the menu, the
    // typing and key capture are served.
    void inputStep() {
        if(window_.focused() || !window_.opened()) {
            if(capture_)captureStep();
            else if(typing_.done)typeStep();
            else {
                for(const MenuKey key:steps_.step(held(),now_))menu.press(key);
                const bool copy_down=HostInput::keyDown(VK_CONTROL) && HostInput::keyDown('C');
                if(copy_down && !copy_held_ && on_copy)on_copy();
                copy_held_=copy_down;
                const bool paste_down=(HostInput::keyDown(VK_CONTROL) && HostInput::keyDown('V')) || (HostInput::keyDown(VK_SHIFT) && HostInput::keyDown(VK_INSERT));
                if(paste_down && !paste_held_ && on_paste)on_paste();
                paste_held_=paste_down;
            }
            if(later_) {const auto action=std::move(later_);later_=nullptr;action();}
        }
        if(tick_ && now_>=next_tick_) {
            next_tick_=now_+tick_ms_;tick_();
            if(later_) {const auto action=std::move(later_);later_=nullptr;action();}
        }
    }

    static std::string keyName(unsigned key) {
        if(!key)return "none";
        char name[64]{};
        UINT scan=MapVirtualKeyA(key,MAPVK_VK_TO_VSC);
        // The arrow and editing keys share scan codes with the number pad: mark them as the extended ones.
        if(key>=0x21 && key<=0x2E)scan|=0x100;
        if(scan && GetKeyNameTextA(LONG(scan<<16),name,sizeof name)>0)return name;
        return "key "+std::to_string(key);
    }
    // `text` on the clipboard, owned by the window (host/clipboard.h); false when the clipboard stayed busy or the
    // window is not open yet.
    bool copy(const std::string& text) {return window_.handle() && clipboard::copy(window_.handle(),text);}
    // The clipboard's text; empty without an open window (tests, which must not depend on the user's clipboard).
    std::string clipboardText() {return window_.handle()?clipboard::text(window_.handle()):std::string();}
    // Ctrl+C on a screen (not while typing): the host's waiting screen copies its code again.
    std::function<void()> on_copy;
    // Ctrl+V or Shift+Insert on a screen (not while typing): the host's waiting screen takes the reply code.
    std::function<void()> on_paste;
    // The character a key types: digits (also the number pad's), letters in lower case, '.' and '-'; 0 for others.
    static char typedCharacter(unsigned key) {
        if(key>='0' && key<='9')return char(key);
        if(key>=VK_NUMPAD0 && key<=VK_NUMPAD9)return char('0'+key-VK_NUMPAD0);
        if(key>='A' && key<='Z')return char(key-'A'+'a');
        if(key==VK_OEM_PERIOD || key==VK_DECIMAL)return '.';
        if(key==VK_OEM_MINUS || key==VK_SUBTRACT)return '-';
        return 0;
    }

private:
    std::chrono::steady_clock::time_point run_start_{};
    ViewerWindow& window_;HostInput& input_;MenuRenderer renderer_;MenuInput steps_;std::function<void()> later_;
    std::function<void(Captured)> capture_;std::string prompt_;
    struct Typing {std::string prompt,text,allowed;std::size_t length=0;std::function<void(std::string)> done;} typing_;
    std::function<void()> tick_;unsigned tick_ms_=0;std::uint64_t next_tick_=0;
    std::array<bool,256> keys_{};std::uint32_t buttons_=0;std::uint64_t now_=0;bool copy_held_=false,paste_held_=false;

    unsigned held() {
        unsigned mask=menuButtons(input_.gamepad());
        const auto set=[&](MenuKey key,bool on){if(on)mask|=1u<<unsigned(key);};
        set(MenuKey::Up,HostInput::keyDown(VK_UP));set(MenuKey::Down,HostInput::keyDown(VK_DOWN));
        set(MenuKey::Left,HostInput::keyDown(VK_LEFT));set(MenuKey::Right,HostInput::keyDown(VK_RIGHT));
        set(MenuKey::Confirm,HostInput::keyDown(VK_RETURN) || HostInput::keyDown(VK_SPACE));
        set(MenuKey::Back,HostInput::keyDown(VK_BACK) || HostInput::keyDown(VK_ESCAPE));
        set(MenuKey::PrevTab,HostInput::keyDown(VK_PRIOR) || HostInput::keyDown('Q'));
        set(MenuKey::NextTab,HostInput::keyDown(VK_NEXT) || HostInput::keyDown('E'));
        return mask;
    }
    void snapshot() {
        for(unsigned key=8;key<255;++key)keys_[key]=HostInput::keyDown(std::uint8_t(key));
        buttons_=input_.gamepad().buttons;
    }
    void captureStep() {
        Captured got;bool cancelled=false;
        for(unsigned key=8;key<255 && !got.key;++key) {
            // The generic Shift, Control and Alt codes repeat their left and right forms.
            if(key==VK_SHIFT || key==VK_CONTROL || key==VK_MENU)continue;
            const bool down=HostInput::keyDown(std::uint8_t(key));
            if(down && !keys_[key]) {if(key==VK_ESCAPE)cancelled=true;else got.key=key;}
            keys_[key]=down;
        }
        const auto pad=input_.gamepad();
        for(unsigned b=0;b<GamepadState::Count && !got.key && got.button==GamepadState::Count;++b)
            if((pad.buttons>>b&1) && !(buttons_>>b&1))got.button=b;
        buttons_=pad.buttons;
        if(!cancelled && !got.key && got.button==GamepadState::Count)return;
        const auto done=std::move(capture_);capture_=nullptr;prompt_.clear();
        if(!cancelled)done(got);
        steps_.swallow(~0u,now_); // Whatever is held now is not a menu press.
    }
    void typeStep() {
        bool enter=false,cancel=false;
        for(unsigned key=8;key<255;++key) {
            const bool down=HostInput::keyDown(std::uint8_t(key));
            if(down && !keys_[key]) {
                if(key==VK_RETURN)enter=true;
                else if(key==VK_ESCAPE)cancel=true;
                else if(key==VK_BACK) {if(!typing_.text.empty())typing_.text.pop_back();}
                else if((key=='V' && HostInput::keyDown(VK_CONTROL)) || (key==VK_INSERT && HostInput::keyDown(VK_SHIFT)))
                    typing_.text=clipboard::pastedInto(typing_.text,clipboardText(),typing_.allowed,typing_.length);
                else if(HostInput::keyDown(VK_CONTROL)) {}
                else if(const char c=typedCharacter(key);c && typing_.allowed.find(c)!=std::string::npos && typing_.text.size()<typing_.length)typing_.text+=c;
            }
            keys_[key]=down;
        }
        prompt_=typing_.prompt+": "+typing_.text+"_";
        if(!enter && !cancel)return;
        const auto done=std::move(typing_.done);const auto text=typing_.text;
        typing_={};prompt_.clear();
        if(enter)done(text);
        steps_.swallow(~0u,now_); // Whatever is held now is not a menu press.
    }
};

// The settings screens. `changed` runs after every change (apply it, save it).
namespace menu_screens {
inline MenuEntry toggle(std::string label,bool& value,std::function<void()> changed,std::string note={}) {
    MenuEntry e=menuToggle(std::move(label),value,std::move(note));
    e.adjust=[&value,changed](int){value=!value;changed();};return e;
}
inline MenuEntry number(std::string label,unsigned& value,unsigned low,unsigned high,unsigned step,std::string unit,std::function<void()> changed,std::string note={}) {
    MenuEntry e=menuNumber(std::move(label),value,low,high,step,std::move(unit),std::move(note));
    const auto adjust=e.adjust;e.adjust=[adjust,changed](int direction){adjust(direction);changed();};return e;
}
// The settings, grouped (the user, 2026-11-12: the launcher felt bloated; their choice of Play / Online / Settings):
// Graphics (the five main choices, the rest under More), Controls, Sound and Game files, from the launcher's Settings
// and the in-game menu alike. What the game takes at its start says "From the next start" in its note.
inline MenuScreen graphicsMore(MenuHost& host,Settings& s,std::function<void()> changed) {
    MenuScreen screen;screen.title="More graphics settings";
    const unsigned largest=std::min(host.window().largestScale(),Settings::max_window_scale);
    if(s.window_scale>largest)s.window_scale=largest;
    // Integer scaling and the window's size apply to a window; the whole screen is always filled.
    const auto windowed=[&s]{return !s.fullscreen;};
    screen.entries.push_back(number("Window size",s.window_scale,1,largest,1,"x",changed,"In a window: a multiple of 640 x 448. "+std::to_string(largest)+"x is the nearest to this screen."));
    screen.entries.back().available=windowed;
    screen.entries.push_back(toggle("Integer scaling",s.integer_scaling,changed,"In a window. On: whole multiples of the picture, sharp. Off: stretched to the window."));
    screen.entries.back().available=windowed;
    screen.entries.push_back(toggle("Variable refresh rate",s.variable_refresh,changed,"For FreeSync, G-Sync or VRR displays: each picture shown the moment it is ready. Leave off on other displays (they would tear). From the next start."));
    screen.entries.push_back(toggle("Low input lag",s.low_input_lag,changed,"Each picture shown as soon as the game has drawn it, a frame sooner after a button. From the next start."));
    MenuEntry outline=toggle("HD outline",s.hd_outline,changed,"With super-sampling: the fighters' ink outline drawn at the full resolution, smooth instead of in the game's pixel steps. From the next start.");
    outline.available=[&s]{return s.super_sampling>1;};
    screen.entries.push_back(outline);
    screen.entries.push_back(toggle("Light depth of field",s.light_depth_of_field,changed,"The fights' distance blurred at a quarter of the game's strength, so distant detail shows. Off: the game's own blur. From the next start."));
    MenuEntry buttons;buttons.label="Button art";
    buttons.value=[&s]{return std::string(s.playstation_buttons?"PlayStation":"Xbox");};
    buttons.adjust=[&s,changed](int){s.playstation_buttons=!s.playstation_buttons;changed();};
    buttons.note="With HD textures: the pack's PlayStation buttons, or its Xbox ones. From the next start.";
    buttons.available=[&s]{return s.hd_textures;};
    screen.entries.push_back(buttons);
    screen.entries.push_back(toggle("Frame rate display",s.show_frame_rate,changed,"Pictures per second in the corner: 60 in menus, 30 in fights."));
    return screen;
}
// `pack`: the launcher's look in data/textures, the pack's folder name or empty when there is none; not given (the
// in-game menu), the entry does not say.
inline MenuScreen graphics(MenuHost& host,Settings& s,std::function<void()> changed,std::function<std::optional<std::string>()> pack={}) {
    MenuScreen screen;screen.title="Graphics";
    screen.entries.push_back(toggle("Fullscreen",s.fullscreen,changed,"Fills the screen at the picture's shape. Off: a window (its size under More)."));
    MenuEntry hd=toggle("HD textures",s.hd_textures,changed,"A PCSX2 texture pack in data/textures (its folder holds \"replacements\"). From the next start.");
    if(pack) {
        // A pack that is not found says so where the setting is, not by a game without HD textures.
        const auto found=pack(); // Looked for once, when the screen opens.
        const bool there=found && !found->empty();
        hd.value=[&s,there]{return std::string(!s.hd_textures?"Off":there?"On":"On, no pack found");};
        if(there)hd.note="The pack \""+*found+"\" in data/textures. From the next start.";
        else hd.note="No pack in data/textures: put the pack's folder there (the folder that holds \"replacements\").";
    }
    screen.entries.push_back(hd);
    MenuEntry samples;samples.label="Super-sampling";
    samples.value=[&s]{return s.super_sampling==1?std::string("Off"):std::to_string(s.super_sampling)+"x";};
    samples.adjust=[&s,changed](int direction) { // 1, 2, 4, 8, 16, round.
        s.super_sampling=direction<0?(s.super_sampling==1?16:s.super_sampling/2):(s.super_sampling==16?1:s.super_sampling*2);changed();
    };
    samples.note="Smoother edges, finer textures; 16x is the sharpest. From the next start.";
    screen.entries.push_back(samples);
    screen.entries.push_back(toggle("Widescreen",s.widescreen,changed,"16:9: the game draws a wider view. Menus and the HUD are stretched. From the next start."));
    {
        // Frame rate target: the pictures a second in fights and the open world; above 30 they are in-between pictures between the game's.
        MenuEntry target;target.label="Frame rate target";target.kind=MenuEntry::Kind::Choice;
        target.options={"30 (as the game)","60","90","120"};
        static constexpr unsigned values[4]={30,60,90,120};
        const auto index=[&s]()->unsigned {for(unsigned n=0;n<4;++n)if(values[n]==s.frame_rate_target)return n;return 0;};
        const auto set=[&s,changed](unsigned n){if(n<4){s.frame_rate_target=values[n];s.sixty_fps=n>0;changed();}};
        target.current=index;target.select=set;
        const auto names=target.options;
        target.value=[index,names]{return names[index()];};
        target.adjust=[index,set](int direction){set((index()+(direction>0?1:3))%4);};
        target.note="The pictures a second in fights and the open world of the adventure: the game draws 30; the others add pictures between them (the fight itself is unchanged). Applies at once. Each step draws every frame again: more video memory and work (the internal resolution lowers itself if the card cannot keep up).";
        screen.entries.push_back(target);
    }
    screen.entries.push_back(menuAction("More",[&host,&s,changed]{host.menu.open(graphicsMore(host,s,changed));},
        "Window size, integer scaling, variable refresh, low input lag, HD outline, depth of field, button art, frame rate display."));
    return screen;
}
// `files`: the launcher's disc and card entries, put first (the in-game menu has none).
inline MenuScreen gameFiles(Settings& s,std::function<void()> changed,std::vector<MenuEntry> files={}) {
    MenuScreen screen;screen.title="Game files";
    screen.entries=std::move(files);
    screen.entries.push_back(toggle("Fast loading",s.fast_loading,changed,"Silent loading waits (black screens while the game reads the disc) pass as fast as the machine allows. From the next start."));
    screen.entries.push_back(toggle("Quick start",s.quick_start,changed,"The game starts at its main menu with your save loaded; the logos, the opening film and the title pass unseen. Without a save it stops at the title. From the next start."));
    return screen;
}
inline MenuScreen sound(Settings& s,std::function<void()> changed) {
    MenuScreen screen;screen.title="Sound";
    screen.entries.push_back(number("Master volume",s.master_volume,0,100,5,"%",changed));
    screen.entries.push_back(number("Music",s.music_volume,0,100,5,"%",changed,"Music and the films' sound."));
    screen.entries.push_back(number("Voices",s.voice_volume,0,100,5,"%",changed,"Spoken lines: the announcer and the characters' dialogue."));
    screen.entries.push_back(number("Effects",s.effects_volume,0,100,5,"%",changed,"Sound effects."));
    return screen;
}
inline MenuScreen fastForward(MenuHost& host,Settings& s,std::function<void()> changed) {
    MenuScreen screen;screen.title="Fast forward";
    MenuEntry key;key.label="Key";key.value=[&s]{return MenuHost::keyName(s.fast_forward_key);};
    key.confirm=[&host,&s,changed]{host.capture("Press the key for fast forward (Escape cancels)",[&s,changed](MenuHost::Captured c){if(c.key) {s.fast_forward_key=c.key;changed();}});};
    key.note="Confirm, then press the key.";
    MenuEntry button;button.label="Gamepad button";button.value=[&s]{return std::string(GamepadState::labels[s.fast_forward_button]);};
    button.confirm=[&host,&s,changed]{host.capture("Press the gamepad button for fast forward (Escape cancels)",[&s,changed](MenuHost::Captured c){if(c.button!=GamepadState::Count) {s.fast_forward_button=c.button;changed();}});};
    button.note="Confirm, then press the button. The game no longer sees that button.";
    screen.entries.push_back(key);screen.entries.push_back(button);
    screen.entries.push_back(menuAction("Clear the gamepad button",[&s,changed]{s.fast_forward_button=GamepadState::Count;changed();}));
    screen.entries.push_back(toggle("Switch instead of hold",s.fast_forward_toggle,changed,"Off: fast while held. On: each press switches it."));
    return screen;
}
// Which key and which gamepad button each PS2 button is.
inline MenuScreen buttonMapping(MenuHost& host,Settings& s,std::function<void()> changed) {
    static constexpr const char* labels[16]={"Select","L3","R3","Start","Up","Right","Down","Left","L2","R2","L1","R1","Triangle","Circle","Cross","Square"};
    static constexpr unsigned order[16]={14,13,15,12,4,6,7,5,10,11,8,9,3,0,1,2}; // Face buttons first.
    MenuScreen screen;screen.title="Button mapping";
    for(const unsigned n:order) {
        MenuEntry e;e.label=labels[n];
        e.value=[&s,n]{return MenuHost::keyName(s.mapping.keys[n])+"  -  "+std::string(GamepadState::labels[s.mapping.buttons[n]]);};
        e.confirm=[&host,&s,n,changed]{
            host.capture(std::string("Press a key or a gamepad button for ")+labels[n]+" (Escape cancels)",[&s,n,changed](MenuHost::Captured c) {
                if(c.key)s.mapping.keys[n]=std::uint8_t(c.key);else s.mapping.buttons[n]=GamepadState::Button(c.button);
                changed();
            });
        };
        e.note="Keyboard key  -  gamepad button. Confirm, then press the new one.";
        screen.entries.push_back(e);
    }
    screen.entries.push_back(menuAction("Reset to defaults",[&s,changed] {
        const unsigned sensitivity=s.mapping.stick_sensitivity;s.mapping=InputMapping{};s.mapping.stick_sensitivity=sensitivity;changed();
    },"The keys and gamepad buttons as the program came."));
    return screen;
}
inline MenuScreen controls(MenuHost& host,Settings& s,std::function<void()> changed) {
    MenuScreen screen;screen.title="Controls";
    screen.entries.push_back(menuAction("Button mapping",[&host,&s,changed]{host.menu.open(buttonMapping(host,s,changed));},"The key and the gamepad button of each PS2 button."));
    screen.entries.push_back(number("Stick sensitivity",s.mapping.stick_sensitivity,50,200,10,"%",changed,"How far the game sees the sticks pushed. 100%: as they are."));
    screen.entries.push_back(menuAction("Fast forward",[&host,&s,changed]{host.menu.open(fastForward(host,s,changed));}));
    screen.entries.push_back(toggle("Menu on Start + Select",s.overlay_start_select,changed,"Opens the in-game menu. Off: both stick buttons. The PS button and Escape always do."));
    screen.entries.push_back(toggle("Player 2 controller",s.second_controller,changed,"A second controller for 1P vs 2P: the second gamepad, or the keyboard when only one gamepad is connected. From the next start."));
    screen.entries.push_back(toggle("Beam struggles by buttons",s.struggle_buttons,changed,"Mash Square (X on an Xbox pad) to push in a beam struggle; turning the sticks still works. From the next start."));
    return screen;
}
// The settings as a window with tabs (MenuScreen::tabs), the in-game menu (the user, 2026-12-04: after the BT4 recomp's).
// Cheats (host/complete_save.h): a save completed to 100% put on the memory card, the player's own kept and put back by the second line.
// Only from the launcher: the running game holds the card and would write its own save over it.
inline std::vector<MenuEntry> cheatEntries(Settings& s) {
    wchar_t module[MAX_PATH];const auto length=GetModuleFileNameW(nullptr,module,MAX_PATH);
    const std::filesystem::path program=std::filesystem::path(std::wstring(module,length));
    const bool in_game=program.filename()==L"bt2-entry-probe.exe";
    const auto message=std::make_shared<std::string>();
    const auto folders=std::make_shared<GameFolders>(program.parent_path());
    MenuEntry unlock=menuAction("Unlock everything",[&s,folders,message]{*message=complete_save::unlock(*folders,s);},
        "Puts a save completed to 100% on the memory card in slot 1: every character, costume and stage open. Your own save is copied to user/save-backups first; \"Restore my save\" puts it back. Needs data/complete-save.");
    unlock.available=[in_game]{return !in_game;};
    MenuEntry restore=menuAction("Restore my save",[&s,folders,message]{*message=complete_save::restore(*folders,s);},
        "Puts back the save that was on the card before Unlock everything (the latest copy in user/save-backups).");
    restore.available=[in_game]{return !in_game;};
    MenuEntry result;result.label=in_game?"Close the game first":"Result";result.enabled=false;
    result.value=[message,in_game]{return in_game?std::string("Open the launcher's settings"):*message;};
    return {unlock,restore,result};
}
inline MenuScreen cheats(Settings& s) {
    MenuScreen screen;screen.title="Cheats";screen.entries=cheatEntries(s);return screen;
}

// Every setting sits in the tab of its kind; a tab with nothing to set yet is locked (shown, not enterable). `exits` (the
// in-game menu's way out of the game: the title screen, the launcher, quitting) make a last tab, "Exit" (the user, 2026-12-05:
// the menu opens straight into the settings, without a first screen).
inline MenuScreen settingsTabs(MenuHost& host,Settings& s,std::function<void()> changed,
                               std::function<std::optional<std::string>()> pack={},std::vector<MenuEntry> files={},std::vector<MenuEntry> exits={}) {
    MenuScreen screen;screen.title="Settings";
    const auto take=[](const MenuScreen& from,std::initializer_list<const char*> labels) {
        std::vector<MenuEntry> out;
        for(const char* label:labels) {
            for(const auto& e:from.entries)if(e.label==label) {out.push_back(e);break;}
        }
        return out;
    };
    const MenuScreen video=graphics(host,s,changed,pack),more=graphicsMore(host,s,changed),pad=controls(host,s,changed),
                     files_screen=gameFiles(s,changed,std::move(files)),audio=sound(s,changed);
    const auto join=[](std::vector<MenuEntry> a,const std::vector<MenuEntry>& b){a.insert(a.end(),b.begin(),b.end());return a;};
    const auto choice=[](std::vector<MenuEntry> list) {for(auto& e:list)if(e.kind==MenuEntry::Kind::Plain && e.adjust && !e.confirm)e.kind=MenuEntry::Kind::Choice;return list;};
    MenuTab t;
    t.name="Video";
    t.entries=choice(join(join(take(video,{"Fullscreen"}),take(more,{"Window size","Integer scaling","Variable refresh rate"})),
                          join(take(video,{"Super-sampling","Widescreen","Frame rate target"}),take(more,{"Low input lag"}))));
    {
        // V-sync: on, the pictures are shown at the display's refresh (even, no tearing); off, each at once (the lowest delay; tearing on a fixed display).
        MenuEntry v=toggle("V-sync",s.vsync,changed,"On: each picture waits for the display's refresh (even, without tearing). Off: each picture is shown at once, for the least delay; a fixed-rate display can tear. Applies at once.");
        t.entries.push_back(v);
    }
    std::vector<MenuEntry> after_resolution; // Entries that go right after "Internal resolution".
    for(auto& e:t.entries) {
        if(e.label=="Window size") { // The window's size from a list of resolutions: multiples of the picture and 16:9 sizes.
            e.label="Window resolution";e.kind=MenuEntry::Kind::Choice;e.confirm=nullptr;
            struct Size {unsigned width,height,scale;std::string name;};
            std::vector<Size> sizes;
            const unsigned largest=std::min(host.window().largestScale(),Settings::max_window_scale);
            const unsigned screen_width=unsigned(GetSystemMetrics(SM_CXSCREEN)),screen_height=unsigned(GetSystemMetrics(SM_CYSCREEN));
            for(unsigned n=1;n<=largest;++n)sizes.push_back({0,0,n,std::to_string(640*n)+" x "+std::to_string(448*n)+" ("+std::to_string(n)+"x the game)"});
            for(const auto& [w,h,name]:{std::tuple<unsigned,unsigned,const char*>{1280,720,"720p"},{1600,900,"900p"},{1920,1080,"1080p"},{2560,1440,"1440p"},{3200,1800,"1800p"},{3840,2160,"4K"}})
                if(w<=screen_width && h<=screen_height)sizes.push_back({w,h,0,std::to_string(w)+" x "+std::to_string(h)+" ("+name+")"});
            const auto index=[&s,sizes]()->unsigned {
                for(unsigned n=0;n<sizes.size();++n) {
                    if(s.window_width && s.window_height?sizes[n].width==s.window_width && sizes[n].height==s.window_height:!sizes[n].width && sizes[n].scale==s.window_scale)return n;
                }
                return 0;
            };
            for(const auto& size:sizes)e.options.push_back(size.name);
            e.current=index;
            e.select=[&s,sizes,changed](unsigned n) {
                if(n>=sizes.size())return;
                s.window_scale=sizes[n].scale?sizes[n].scale:s.window_scale;s.window_width=sizes[n].width;s.window_height=sizes[n].height;changed();
            };
            e.value=[index,sizes]{return sizes[index()].name;};
            e.adjust=[index,sizes,&s,changed](int direction) {
                const unsigned count=unsigned(sizes.size()),n=(index()+(direction>0?1:count-1))%count;
                s.window_scale=sizes[n].scale?sizes[n].scale:s.window_scale;s.window_width=sizes[n].width;s.window_height=sizes[n].height;changed();
            };
            e.note="The window's size (when the game is not full screen): multiples of the picture, and 720p to 4K sizes that fit this screen. The picture keeps its shape inside the window. Applies at once.";
            e.available=[&s]{return !s.fullscreen;};
        } else if(e.label=="Super-sampling") { // The picture's internal resolution, named as such.
            // Two settings, as the renderer has them: the size (1x, 2x, 4x the original picture) and the smoothing of its edges (samples).
            // Samples: 1x: 1 or 2; 2x: 4, 8 or 16; 4x: 16 (drawn once per pixel, the smoothing is the size's own).
            e.label="Internal resolution";e.kind=MenuEntry::Kind::Choice;e.confirm=nullptr;
            e.options={"1x  (640 x 448, original)","2x  (1280 x 896)","4x  (2560 x 1792, very heavy)"};
            const auto size=[&s]()->unsigned {return s.super_sampling>=16 && s.quad_scanout?2u:s.super_sampling>=4?1u:0u;};
            const auto smoothing=[&s]()->unsigned { // 0 off, 1 medium, 2 high.
                switch(s.super_sampling) {case 2:return 1u;case 8:return 1u;case 16:return 2u;default:return 0u;}
            };
            const auto apply=[&s,changed](unsigned new_size,unsigned level) {
                if(new_size==0){s.super_sampling=level>0?2u:1u;s.quad_scanout=false;}
                else if(new_size==1){s.super_sampling=level==0?4u:level==1?8u:16u;s.quad_scanout=false;}
                else {s.super_sampling=16;s.quad_scanout=true;}
                changed();
            };
            e.current=size;
            e.select=[apply,smoothing](unsigned n){if(n<3)apply(n,smoothing());};
            {const auto names=e.options;e.value=[size,names]{return names[size()];};}
            e.adjust=[apply,size,smoothing](int direction){apply((size()+(direction>0?1:2))%3,smoothing());};
            e.note="The size the game is drawn at: 1x, 2x or 4x the original 640 x 448 (the renderer has no other sizes: no 3x or 4K). 2x is plenty for most cards and the right choice with 60 fps; 4x is very heavy (a card like an RX 6800 XT or better) and can flicker in the open world. Applies at once.";
            MenuEntry edges;edges.label="Edge smoothing";edges.kind=MenuEntry::Kind::Choice;
            edges.options={"Off","Medium","High"};
            edges.current=smoothing;
            edges.select=[apply,size](unsigned n){if(n<3)apply(size(),n);};
            edges.value=[smoothing]{static const char* names[3]={"Off","Medium","High"};return std::string(names[smoothing()]);};
            edges.adjust=[apply,size,smoothing](int direction){apply(size(),(smoothing()+(direction>0?1:2))%3);};
            edges.available=[&s]{return !(s.super_sampling>=16 && s.quad_scanout);};
            edges.note="How much the edges are smoothed at the chosen size (more samples per pixel: 2x draws 4, 8 or 16). Not with 4x, which is drawn once per pixel. Applies at once.";
            after_resolution.push_back(edges);
        } else if(e.label=="Widescreen") { // Named as the choice it is.
            e.label="Aspect ratio";e.kind=MenuEntry::Kind::Choice;e.confirm=nullptr;
            e.options={"4:3 original","16:9 widescreen"};
            e.current=[&s]()->unsigned {return s.widescreen?1u:0u;};
            e.select=[&s,changed](unsigned n){s.widescreen=n==1;changed();};
            e.value=[&s]{return std::string(s.widescreen?"16:9 widescreen":"4:3 original");};
            e.adjust=[&s,changed](int){s.widescreen=!s.widescreen;changed();};
            e.note="4:3 as the game came, or 16:9: the game draws a wider view (menus and the HUD are stretched).";
        }
    }
    for(std::size_t n=0;n<t.entries.size();++n)
        if(t.entries[n].label=="Internal resolution") {t.entries.insert(t.entries.begin()+long(n)+1,after_resolution.begin(),after_resolution.end());break;}
    {
        MenuEntry filtering;filtering.label="2D filtering";filtering.kind=MenuEntry::Kind::Choice;
        filtering.value=[&s]{return std::string(s.smooth_filter?"Smooth":"Sharp (console)");};
        filtering.adjust=[&s,changed](int){s.smooth_filter=!s.smooth_filter;changed();};
        filtering.options={"Sharp (console)","Smooth"};
        filtering.current=[&s]()->unsigned {return s.smooth_filter?1u:0u;};
        filtering.select=[&s,changed](unsigned n){s.smooth_filter=n==1;changed();};
        filtering.note="Sharp: the picture's pixels as they are when the window is a whole multiple. Smooth: always filtered. Applies at once.";
        t.entries.push_back(filtering);
    }
    {
        // Display: the screen the game uses (full screen fills it; a window goes there).
        const auto screens=ViewerWindow::screens();
        if(!screens.empty()) {
            MenuEntry display;display.label="Display";display.kind=MenuEntry::Kind::Choice;
            display.options.push_back("Chosen by the desktop");
            for(unsigned n=0;n<screens.size();++n)display.options.push_back("Display "+std::to_string(n+1)+" ("+std::to_string(screens[n].first)+" x "+std::to_string(screens[n].second)+")");
            const unsigned count=unsigned(display.options.size());
            auto options=display.options;
            display.current=[&s,count]()->unsigned {return std::min(s.display,count-1);};
            display.select=[&s,count,changed](unsigned n){if(n<count){s.display=n;changed();}};
            display.value=[&s,options]{return options[std::min<std::size_t>(s.display,options.size()-1)];};
            display.adjust=[&s,count,changed](int direction){s.display=(s.display+(direction>0?1:count-1))%count;changed();};
            display.note="The screen the game uses: full screen fills it, a window moves there. Applies at once.";
            t.entries.push_back(display);
        }
    }
    t.entries.push_back(number("Distance blur",s.distance_blur,0,100,5,"%",changed,"The fights' depth of field, in percent of the game's own blur (100%: the game's). Applies at once."));
    screen.tabs.push_back(t);
    // Entries of what the BT4 recomp has and this port has not (yet): shown, grey, not choosable.
    const auto locked=[](std::string label,MenuEntry::Kind kind,std::string value={}) {
        MenuEntry e;e.label=std::move(label);e.kind=kind;e.enabled=false;e.note="Not available in this port yet.";
        if(kind==MenuEntry::Kind::Toggle)e.checked=[]{return false;};
        if(kind==MenuEntry::Kind::Slider)e.fraction=[]{return 0.0;};
        if(!value.empty())e.value=[value]{return value;};
        return e;
    };
    t=MenuTab{};t.name="Effects";
    t.entries=choice(join(take(video,{"HD textures"}),take(more,{"HD outline"})));
    for(auto& e:t.entries)if(e.label=="HD textures")
        e.note="Replaces the game's textures with the pack in data/textures. With the modified DX disc the fighters' bodies keep their own textures (the pack was made for the retail disc); screens, text, stages and the rest are replaced. From the next start.";
    for(auto& e:t.entries)if(e.label=="HD outline")e.label="Outline";
    {
        MenuEntry budget=number("HD texture memory",s.hd_budget,256,4096,256," MB",changed,"With HD textures: the video memory their cache may use. A card that runs out of memory slows the game to a crawl: leave room for the picture (the higher the internal resolution and 60 fps, the more it needs). From the next start.");
        budget.available=[&s]{return s.hd_textures;};
        t.entries.push_back(budget);
    }
    {
        // The edge filter on the finished picture (gs/gpu/native/shaders/edge_smooth.comp): the edges no sample smooths.
        MenuEntry filter;filter.label="Edge filter";filter.kind=MenuEntry::Kind::Choice;
        filter.options={"Off","Light","Strong"};
        filter.current=[&s]()->unsigned {return std::min(s.edge_filter,2u);};
        filter.select=[&s,changed](unsigned n){if(n<3){s.edge_filter=n;changed();}};
        filter.value=[&s]{static const char* names[3]={"Off","Light","Strong"};return std::string(names[std::min(s.edge_filter,2u)]);};
        filter.adjust=[&s,changed](int direction){s.edge_filter=(std::min(s.edge_filter,2u)+(direction>0?1:2))%3;changed();};
        filter.note="Smooths the jagged edges of the finished picture, for almost no cost: the best fit for 1x and the high frame rates, where the card cannot afford many samples. Light keeps the picture sharp; Strong also softens small specks. The port's menus are not filtered. Applies at once.";
        t.entries.push_back(filter);
    }
    {
        MenuEntry sharp=toggle("Sharp stage blur",s.sharp_stage_blur,changed,"With an internal resolution above 1x: the stage's blurred distance and glows are read at the full resolution with smooth filtering, instead of in blocks of the game's pixels. May show small seams in some effects. Applies at once.");
        sharp.available=[&s]{return s.super_sampling>1;};
        t.entries.push_back(sharp);
    }
    // The depth of field, from the Video tab: an effect.
    for(auto& tab:screen.tabs)
        for(auto e=tab.entries.begin();e!=tab.entries.end();++e)if(e->label=="Distance blur") {t.entries.push_back(*e);tab.entries.erase(e);break;}
    // Still to come: each needs the game's own pass found in its picture first (docs/plans/graphics/IMAGE_QUALITY_PLAN.md, step 8).
    for(const char* name:{"See-through tint","Depth tint","Glare and glow","Movement blur","Weather"})t.entries.push_back(locked(name,MenuEntry::Kind::Toggle));
    t.entries.push_back(locked("Weather amount",MenuEntry::Kind::Choice,"Full"));
    for(const char* name:{"Glow strength","Glare strength"})t.entries.push_back(locked(name,MenuEntry::Kind::Slider));
    screen.tabs.push_back(t);
    t=MenuTab{};t.name="Audio";t.entries=audio.entries;screen.tabs.push_back(t);
    t=MenuTab{};t.name="UI";t.entries=choice(take(more,{"Button art","Frame rate display"}));
    t.entries.push_back(locked("Menu language",MenuEntry::Kind::Choice,"English"));
    t.entries.push_back(locked("HUD style",MenuEntry::Kind::Choice,"Original"));
    {
        // Menu font: the typeface of the port's own menus (this settings screen, the launcher); the game's own text is a bitmap font of the game.
        static const std::vector<std::string> faces{"Segoe UI","Comic Sans MS","Arial","Verdana","Tahoma","Trebuchet MS","Georgia","Times New Roman","Consolas","Impact"};
        MenuEntry font;font.label="Menu font";font.kind=MenuEntry::Kind::Choice;
        for(const auto& f:faces)font.options.push_back(f=="Segoe UI"?"Segoe UI (default)":f);
        const auto index=[&s]()->unsigned {for(unsigned n=0;n<faces.size();++n)if(faces[n]==(s.ui_font.empty()?"Segoe UI":s.ui_font))return n;return 0;};
        font.current=index;
        font.select=[&s,changed](unsigned n){if(n<faces.size()){s.ui_font=n==0?std::string():faces[n];setUiFont(s.ui_font);changed();}};
        font.value=[index]{return faces[index()];};
        font.adjust=[&s,index,changed](int direction){const unsigned count=unsigned(faces.size()),n=(index()+(direction>0?1:count-1))%count;s.ui_font=n==0?std::string():faces[n];setUiFont(s.ui_font);changed();};
        font.note="The typeface of this settings screen and the launcher. Applies at once. (The game's own pause menu keeps the game's font.)";
        t.entries.push_back(font);
    }
    screen.tabs.push_back(t);
    t=MenuTab{};t.name="Controls";t.entries=pad.entries;
    t.entries.push_back(number("Struggle strength",s.struggle_power,50,500,25,"%",changed,"With Beam struggles by buttons: what each press of Square is worth in a beam struggle, in percent. The CPU's best push is the most a frame can give, so a high value evens a human's mashing with it. Applies at once."));
    screen.tabs.push_back(t);
    {
        // Cheats: a save completed to 100% put on the memory card (host/complete_save.h), the player's own kept and put back by the second
        // line. Only from the launcher: the running game holds the card and would write its own save over it.
        t=MenuTab{};t.name="Cheats";t.entries=cheatEntries(s);
        screen.tabs.push_back(t);
    }
    t=MenuTab{};t.name="Misc";
    t.entries=files_screen.entries;
    {
        MenuEntry saving=toggle("Quick saving",s.quick_saving,changed,"The game's \"Save game data?\" question is answered Yes by itself, with a small icon at the bottom right while it saves. From the next start.");
        t.entries.push_back(saving);
    }
    screen.tabs.push_back(t);
    for(const char* name:{"Online","Spectator"}) {t=MenuTab{};t.name=name;t.locked=true;screen.tabs.push_back(t);}
    {
        // Mods (docs/plans/mods/MODS_PLAN.md): each folder in data/mods, on or off; the chosen ones replace the disc's files from the
        // next start. A folder's mod.txt gives its line's note.
        t=MenuTab{};t.name="Mods";
        wchar_t module[MAX_PATH];const auto length=GetModuleFileNameW(nullptr,module,MAX_PATH);
        const GameFolders folders(std::filesystem::path(std::wstring(module,length)).parent_path());
        const auto names=folders.modFolders();
        t.entries.push_back(toggle("Extra roster slots",s.reserve_slots,changed,"A row of reserve slots after the character select screen's, marked with a red sign: the place for characters mods add. They cannot be chosen. From the next start."));
        for(const auto& name:names) {
            MenuEntry e;e.label=name;e.kind=MenuEntry::Kind::Toggle;
            const auto chosen=[&s,name] {
                std::size_t at=0;const std::string& list=s.mods;
                while(at<=list.size()) {const auto end=std::min(list.find('|',at),list.size());if(list.substr(at,end-at)==name)return true;at=end+1;}
                return false;
            };
            e.checked=chosen;
            e.value=[chosen]{return std::string(chosen()?"On":"Off");};
            e.adjust=[&s,name,chosen,changed](int) {
                std::string kept;std::size_t at=0;const std::string list=s.mods;
                while(at<=list.size()) {const auto end=std::min(list.find('|',at),list.size());const auto part=list.substr(at,end-at);
                    if(!part.empty() && part!=name)kept+=(kept.empty()?"":"|")+part;at=end+1;}
                if(!chosen())kept+=(kept.empty()?"":"|")+name;
                s.mods=kept;changed();
            };
            std::string note;
            {std::ifstream about(folders.mods/name/"mod.txt");std::string line;while(std::getline(about,line) && note.size()<300)note+=(note.empty()?"":" ")+line;}
            e.note=(note.empty()?"Replaces the game's files with the ones in data/mods/"+name+".":note)+" From the next start.";
            t.entries.push_back(e);
        }
        if(names.empty()) {
            MenuEntry e;e.label="No mods";e.enabled=false;
            e.note="Put a mod's folder in data/mods next to the program: its files, at their path on the game's disc (DATA/ZS2US_1.AFS, ...), replace the disc's.";
            t.entries.push_back(e);
            t.locked=true; // Reserve slots are for mods' characters: no mods, nothing to set here.
        }
        screen.tabs.push_back(t);
    }
    t=MenuTab{};t.name="Tech";
    t.entries.push_back(toggle("Debug log",s.debug_log,changed,"Writes the run's figures to user/debug/<date and time>: every picture's time and where it went, the processor, memory and graphics card use each second, the slow moments and what happened just before. For finding what makes the game slow. From the next start."));
    {
        MenuEntry calls=toggle("Record the functions the game calls",s.debug_calls,changed,"With the debug log: lists each function of the game the first time it is called, in calls.log, with the time. For finding the code of a dialog or a screen. Slows the game down; use it for one short test. From the next start.");
        calls.available=[&s]{return s.debug_log;};
        t.entries.push_back(calls);
    }
    {
        MenuEntry dump=toggle("Dump textures without a replacement",s.texture_dump,changed,"With HD textures on: each texture the pack has no replacement for (a character's select picture, a life bar the DX mod changed) is written once to the textures-missing folder, to be upscaled and added to the pack. From the next start.");
        dump.available=[&s]{return s.hd_textures;};
        t.entries.push_back(dump);
    }
    screen.tabs.push_back(t);
    t=MenuTab{};t.name="Updates";t.locked=true;screen.tabs.push_back(t);
    if(!exits.empty()) {t=MenuTab{};t.name="Exit";t.entries=std::move(exits);screen.tabs.push_back(t);}
    // What applies while the game runs (host/live_flags.h, the live hook of the entry probe): its note says so.
    for(auto& tab:screen.tabs)for(auto& e:tab.entries) {
        for(const char* live:{"Variable refresh rate","Low input lag","Outline","Aspect ratio","Fast loading"}) {
            if(e.label!=live)continue;
            const auto at=e.note.find(" From the next start.");
            if(at!=std::string::npos)e.note.erase(at);
            e.note+=e.label=="Aspect ratio"?" Applies at once to what the game draws next: a scene already on screen changes when it is built again.":" Applies at once.";
        }
    }
    return screen;
}
// The settings' groups. `cards`: drawn as a row of cards in the first screen's look (the launcher); the in-game menu
// lists them over the game. `files`: the launcher's disc and card entries for Game files.
inline MenuScreen settingsHub(MenuHost& host,Settings& s,std::function<void()> changed,bool cards,
                              std::function<std::optional<std::string>()> pack={},std::function<std::vector<MenuEntry>()> files={}) {
    MenuScreen screen;screen.title="Settings";
    if(cards) {screen.first_look=true;screen.status=[]{return std::string("Settings");};}
    const auto group=[&](const char* label,const char* text,std::function<void()> open,const char* note) {
        MenuEntry e=menuAction(label,std::move(open),note);
        if(cards) {e.card=true;e.card_text=text;}
        screen.entries.push_back(std::move(e));
    };
    group("Graphics","Picture, HD\n60 fps",[&host,&s,changed,pack]{host.menu.open(graphics(host,s,changed,pack));},"Fullscreen, HD textures, super-sampling, widescreen, 60 fps battles, and more.");
    group("Controls","Buttons, pads\nFast forward",[&host,&s,changed]{host.menu.open(controls(host,s,changed));},"Button mapping, sticks, fast forward, the in-game menu, a second controller.");
    group("Sound","Volumes",[&host,&s,changed]{host.menu.open(sound(s,changed));},"Master, music and effects volume.");
    group("Game files","Disc, memory card\nLoading",[&host,&s,changed,files]{host.menu.open(gameFiles(s,changed,files?files():std::vector<MenuEntry>{}));},
          "The game disc, the memory card in slot 1, fast loading.");
    group("Cheats","Unlock everything\nRestore my save",[&host,&s]{host.menu.open(cheats(s));},"Puts a save completed to 100% on the memory card, keeping yours to put back.");
    return screen;
}
}
#endif
