// The player's settings (docs/plans/launcher/LAUNCHER_PLAN.md): a typed record and its text form,
// one "key = value" per line. A file with an unknown key or a value out of range is refused by name;
// a missing key keeps its default, so older files stay readable.
#pragma once
#include "host/connection_code.h"
#include "host/input_mapping.h"
#include "host/ui_font.h"
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

struct Settings {
    std::string ui_font;            // The typeface of the port's own menus ("": Segoe UI); host/ui_font.h.
    std::string disc;               // The game's disc image: a file name in the data folder (host/game_folders.h).
    bool integer_scaling=true;      // Off: the picture is stretched to the window.
    bool fullscreen=false;
    unsigned window_scale=2;        // Window size as a multiple of the game's picture; the launcher offers what fits the screen.
    bool show_frame_rate=false;
    bool variable_refresh=false;    // Pictures presented without waiting for the display's refresh, for VRR displays (gs/gpu/gpu_window_presenter.cpp), from the next start.
    bool low_input_lag=true;        // Each picture shown as soon as the game has drawn it, a frame before its flip (host/early_picture.h), from the next start.
    unsigned master_volume=100,music_volume=100,voice_volume=100,effects_volume=100; // Percent.
    bool hd_textures=false;         // The texture pack in data/textures (host/game_folders.h), from the next start.
    unsigned super_sampling=4;      // Samples per pixel (1, 2, 4, 8, 16); 4 and more draw at twice the resolution. From the next start.
    bool widescreen=false;          // The game's 16:9 patch (ee/game_patches.h), from the next start.
    bool hd_outline=true;           // Super-sampled: the ink outline per sample (the native pass ink-edges, gs/gpu/native/), from the next start.
    bool light_depth_of_field=false; // The fights' distance blur at a quarter (the native pass dof-weight, gs/gpu/native/), from the next start.
    unsigned frame_rate_target=30;  // The pictures a second in fights and the open world: 30 (the game's), 60, 90 or 120 (in-between pictures, gs/gpu/in_between_frames.h). Applies at once.
    bool sixty_fps=false;           // Derived: the target is above 30 (the files of before the target have this alone). 60 fps battles: pictures between the fight's frames (gs/gpu/in_between_frames.h), from the next start.
    bool playstation_buttons=true;  // HD textures: the pack's PlayStation button art (pack 2's "Original Buttons"), else its Xbox art. From the next start.
    InputMapping mapping;           // Keys and gamepad buttons of the PS2 buttons.
    // Fast forward: a key (virtual-key code, 0 for none) and a gamepad button (Count for none), held
    // or pressed once to switch.
    unsigned fast_forward_key=0x09; // Tab.
    unsigned fast_forward_button=GamepadState::Count;
    bool fast_forward_toggle=false;
    bool fast_loading=true; // Silent loading waits run as fast as the machine allows (host/loading_skip.h), from the next start.
    unsigned distance_blur=100; // The fights' depth of field in percent of the game's own (0 to 100); 100: the game's. Live (host/live_flags.h).
    bool texture_dump=false; // Diagnostic: each texture the HD pack has no replacement for is written to textures-missing (BT2_TEXTURE_DUMP).
    unsigned edge_filter=0;   // The finished picture's edges smoothed (gs/gpu/native/shaders/edge_smooth.comp): 0 off, 1 light, 2 strong. Live.
    std::string mods;            // The mod folders in use (data/mods), their names separated by '|', in order; from the next start.
    bool sharp_stage_blur=false; // The stage's blur layers read per sample: smooth instead of in game-pixel blocks (with super-sampling). Live.
    bool smooth_filter=false; // The picture stretched to the window always filtered (off: filtered only when the stretch is not a whole multiple). Live.
    unsigned display=0;                      // The screen the game uses (0: the one the desktop chooses; 1 and up: in the system's order).
    unsigned window_width=0,window_height=0; // A window size chosen from the list of resolutions (0: the size follows window_scale).
    bool quad_scanout=false; // With 16 samples: the picture drawn at four times the game's size (2560 x 1792) once the window is tall enough; off: twice (1280 x 896).
    bool debug_calls=false; // With the debug log: lists each function the game calls for the first time (slows the game down).
    bool debug_log=false; // Writes user/debug/<date and time>/ for finding what makes the game slow (host/debug_log.h).
    unsigned struggle_power=200; // What a press of Square is worth in a beam struggle, in percent (50 to 500); live (host/live_flags.h).
    bool vsync=true; // Pictures shown at the display's refresh (on); off: each picture at once, with tearing allowed (like variable refresh rate). Live.
    unsigned hd_budget=1536; // MB of video memory the HD texture cache may use (256 to 4096); from the next start.
    bool quick_saving=false; // Autosave: the game's "Save game data?" question is answered Yes by the port, with a small icon (probe/autosave.h).
    bool quick_start=false; // The game starts at its main menu with the save loaded, logos, films and title passed unseen (probe/quick_start.h).
    bool reserve_slots=false; // A row of reserve slots after the character select screen's, for characters mods add (ee/reserve_slots.h), from the next start.
    bool struggle_buttons=true; // Beam struggles pushed by Square or Cross as well as the sticks (ee/struggle_buttons.h), from the next start.
    // What opens the in-game menu on a gamepad besides the DualSense's PS button and Escape:
    // the two stick buttons together, or Start with Select.
    bool overlay_start_select=true; // The gamepad opens the in-game menu with Start + Select held together (off: both stick buttons).

    // Port 2 connected: a second gamepad, or the keyboard when there is one gamepad, plays as player 2
    // (host/input_mapping.h, assignPlayers). From the next start (the game finds its controllers as it boots).
    bool second_controller=false;
    // The card in slot 1: a folder name in the saves folder; empty: none (the game program then makes one).
    std::string memory_card;
    // Online battles (docs/plans/online/ONLINE_BATTLE_PLAN.md): the UDP port hosted or joined, the host's code or address
    // last joined (host/connection_code.h; digits, letters, '.' and '-'), the input delay in fields the host plays with (0: chosen from the round
    // trip), and whether the host opens its port on the router by UPnP.
    unsigned online_port=connection_code::usual_port;
    std::string online_address;
    unsigned online_delay=0;
    bool online_upnp=true;
    static constexpr unsigned max_window_scale=16;
    static constexpr const char* online_address_characters="0123456789abcdefghijklmnopqrstuvwxyz.-";
    bool operator==(const Settings&) const=default;

    std::string text() const {
        std::ostringstream out;
        out<<"ui_font = "<<ui_font<<"\ndisc = "<<disc<<"\nstick_sensitivity = "<<mapping.stick_sensitivity<<"\ninteger_scaling = "<<integer_scaling<<"\nfullscreen = "<<fullscreen<<"\nwindow_scale = "<<window_scale
           <<"\nshow_frame_rate = "<<show_frame_rate<<"\nvariable_refresh = "<<variable_refresh<<"\nlow_input_lag = "<<low_input_lag<<"\nmaster_volume = "<<master_volume<<"\nmusic_volume = "<<music_volume
           <<"\nvoice_volume = "<<voice_volume<<"\neffects_volume = "<<effects_volume<<"\nhd_textures = "<<hd_textures<<"\nsuper_sampling = "<<super_sampling<<"\nwidescreen = "<<widescreen<<"\nhd_outline = "<<hd_outline<<"\nlight_depth_of_field = "<<light_depth_of_field<<"\nsixty_fps = "<<sixty_fps<<"\nplaystation_buttons = "<<playstation_buttons<<"\nfast_forward_key = "<<fast_forward_key
           <<"\nfast_forward_button = "<<buttonName(fast_forward_button)<<"\nfast_forward_toggle = "<<fast_forward_toggle<<"\nfast_loading = "<<fast_loading<<"\nquick_start = "<<quick_start<<"\nstruggle_buttons = "<<struggle_buttons<<"\nreserve_slots = "<<reserve_slots
           <<"\noverlay_start_select = "<<overlay_start_select<<"\nsecond_controller = "<<second_controller<<"\nmemory_card = "<<memory_card
           <<"\nonline_port = "<<online_port<<"\nonline_address = "<<online_address<<"\nonline_delay = "<<online_delay<<"\nonline_upnp = "<<online_upnp<<"\n";
        out<<"frame_rate_target = "<<frame_rate_target<<"\n";
        out<<"quick_saving = "<<quick_saving<<"\ndistance_blur = "<<distance_blur<<"\nedge_filter = "<<edge_filter<<"\nsharp_stage_blur = "<<sharp_stage_blur<<"\nmods = "<<mods<<"\ntexture_dump = "<<texture_dump<<"\nsmooth_filter = "<<smooth_filter<<"\ndisplay = "<<display<<"\nhd_budget = "<<hd_budget<<"\nvsync = "<<vsync<<"\nstruggle_power = "<<struggle_power<<"\ndebug_calls = "<<debug_calls<<"\ndebug_log = "<<debug_log<<"\nquad_scanout = "<<quad_scanout<<"\nwindow_width = "<<window_width<<"\nwindow_height = "<<window_height<<"\n";
        for(unsigned n=0;n<16;++n)out<<"key_"<<PadScript::names[n]<<" = "<<unsigned(mapping.keys[n])<<"\n";
        for(unsigned n=0;n<16;++n)out<<"button_"<<PadScript::names[n]<<" = "<<buttonName(mapping.buttons[n])<<"\n";
        return out.str();
    }
    static Settings parse(const std::string& text) {
        Settings s;
        std::istringstream in(text);std::string line;
        while(std::getline(in,line)) {
            if(!line.empty() && line.back()=='\r')line.pop_back();
            if(line.empty())continue;
            if(line.size()>2 && line.ends_with(" ="))line+=' '; // "key =" with nothing after it is an empty value.
            const auto at=line.find(" = ");
            if(at==std::string::npos)throw std::runtime_error("Settings line is not \"key = value\": "+line);
            const std::string key=line.substr(0,at),value=line.substr(at+3);
            const auto number=[&](unsigned low,unsigned high) {
                if(value.empty() || value.size()>5 || value.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("Setting "+key+" is not a number: "+value);
                const unsigned v=unsigned(std::stoul(value));
                if(v<low || v>high)throw std::runtime_error("Setting "+key+" is out of range: "+value);
                return v;
            };
            const auto button=[&](bool none_allowed) {
                for(unsigned b=0;b<GamepadState::Count;++b)if(value==GamepadState::names[b])return b;
                if(none_allowed && value=="none")return unsigned(GamepadState::Count);
                throw std::runtime_error("Setting "+key+" names no gamepad button: "+value);
            };
            if(key=="disc")s.disc=value;
            else if(key=="ui_font")s.ui_font=value;
            // Keys of older files (folders chosen in a dialog, cards taken off the list): no longer used.
            else if(key=="disc_folder" || key=="card_folder" || key=="hidden_card") {}
            else if(key=="stick_sensitivity")s.mapping.stick_sensitivity=number(50,200);
            else if(key=="integer_scaling")s.integer_scaling=number(0,1);
            else if(key=="fullscreen")s.fullscreen=number(0,1);
            else if(key=="window_scale")s.window_scale=number(1,max_window_scale);
            else if(key=="show_frame_rate")s.show_frame_rate=number(0,1);
            else if(key=="variable_refresh")s.variable_refresh=number(0,1);
            else if(key=="low_input_lag")s.low_input_lag=number(0,1);
            else if(key=="master_volume")s.master_volume=number(0,100);
            else if(key=="music_volume")s.music_volume=number(0,100);
            else if(key=="voice_volume")s.voice_volume=number(0,100);
            else if(key=="effects_volume")s.effects_volume=number(0,100);
            else if(key=="hd_textures")s.hd_textures=number(0,1);
            else if(key=="widescreen")s.widescreen=number(0,1);
            else if(key=="hd_outline")s.hd_outline=number(0,1);
            else if(key=="light_depth_of_field")s.light_depth_of_field=number(0,1);
            else if(key=="sixty_fps") {s.sixty_fps=number(0,1);if(s.sixty_fps && s.frame_rate_target==30)s.frame_rate_target=60;} // A file of before the target.
            else if(key=="frame_rate_target") {
                s.frame_rate_target=number(30,120);
                if(s.frame_rate_target!=30 && s.frame_rate_target!=60 && s.frame_rate_target!=90 && s.frame_rate_target!=120)throw std::runtime_error("Setting frame_rate_target is not 30, 60, 90 or 120: "+value);
                s.sixty_fps=s.frame_rate_target>=60;
            }
            else if(key=="playstation_buttons")s.playstation_buttons=number(0,1);
            else if(key=="super_sampling") {
                s.super_sampling=number(1,16);
                if(s.super_sampling&(s.super_sampling-1))throw std::runtime_error("Setting super_sampling is not 1, 2, 4, 8 or 16: "+value);
            }
            else if(key=="fast_forward_key")s.fast_forward_key=number(0,255);
            else if(key=="fast_forward_button")s.fast_forward_button=button(true);
            else if(key=="fast_forward_toggle")s.fast_forward_toggle=number(0,1);
            else if(key=="fast_loading")s.fast_loading=number(0,1);
            else if(key=="quick_start")s.quick_start=number(0,1);
            else if(key=="quick_saving")s.quick_saving=number(0,1);
            else if(key=="smooth_filter")s.smooth_filter=number(0,1);
            else if(key=="quad_scanout")s.quad_scanout=number(0,1);
            else if(key=="debug_log")s.debug_log=number(0,1);
            else if(key=="struggle_power")s.struggle_power=number(50,500);
            else if(key=="vsync")s.vsync=number(0,1);
            else if(key=="hd_budget")s.hd_budget=number(256,4096);
            else if(key=="debug_calls")s.debug_calls=number(0,1);
            else if(key=="window_width")s.window_width=number(0,16384);
            else if(key=="display")s.display=number(0,16);
            else if(key=="window_height")s.window_height=number(0,16384);
            else if(key=="texture_dump")s.texture_dump=number(0,1);
            else if(key=="distance_blur")s.distance_blur=number(0,100);
            else if(key=="edge_filter")s.edge_filter=number(0,2);
            else if(key=="sharp_stage_blur")s.sharp_stage_blur=number(0,1);
            else if(key=="mods") {
                if(value.size()>2000 || value.find_first_of("\\/:*?\"<>")!=std::string::npos)throw std::runtime_error("Setting mods is not a list of folder names: "+value);
                s.mods=value;
            }
            else if(key=="struggle_buttons")s.struggle_buttons=number(0,1);
            else if(key=="reserve_slots")s.reserve_slots=number(0,1);
            else if(key=="overlay_start_select")s.overlay_start_select=number(0,1);
            else if(key=="second_controller")s.second_controller=number(0,1);
            else if(key=="online_port")s.online_port=number(1,65535);
            else if(key=="online_delay")s.online_delay=number(0,8);
            else if(key=="online_upnp")s.online_upnp=number(0,1);
            else if(key=="online_address") {
                if(value.size()>253 || value.find_first_not_of(online_address_characters)!=std::string::npos)throw std::runtime_error("Setting online_address is not an address: "+value);
                s.online_address=value;
            }
            else if(key=="memory_card") {
                // One folder name. A full path (a card elsewhere, from an older file) is dropped; the
                // launcher or the game program then uses a card of the saves folder.
                const bool full=(value.size()>2 && value[1]==':' && (value[2]=='\\' || value[2]=='/')) || value.starts_with("\\\\");
                if(full)continue;
                if(value.find_first_of("/\\:*?\"<>|")!=std::string::npos || value==".." || value==".")throw std::runtime_error("Setting memory_card is not a folder name: "+value);
                s.memory_card=value;
            }
            else {
                const bool is_key=key.starts_with("key_"),is_button=key.starts_with("button_");
                unsigned index=16;
                if(is_key || is_button)for(unsigned n=0;n<16;++n)if(key.substr(is_key?4:7)==PadScript::names[n])index=n;
                if(index==16)throw std::runtime_error("Unknown setting: "+key);
                if(is_key)s.mapping.keys[index]=std::uint8_t(number(0,255));
                else s.mapping.buttons[index]=GamepadState::Button(button(false));
            }
        }
        return s;
    }
    // The settings in `path`, or nothing when the file does not exist.
    static std::optional<Settings> load(const std::string& path) {
        std::ifstream in(path,std::ios::binary);
        if(!in)return std::nullopt;
        std::ostringstream all;all<<in.rdbuf();
        Settings loaded=parse(all.str());
        setUiFont(loaded.ui_font); // The port's menus use the typeface the player chose.
        return loaded;
    }
    void save(const std::string& path) const {
        std::ofstream out(path,std::ios::binary);
        out<<text();
        if(!out)throw std::runtime_error("Cannot write the settings to "+path);
    }
    static std::string buttonName(unsigned button) {return button<GamepadState::Count?std::string(GamepadState::names[button]):"none";}
};
