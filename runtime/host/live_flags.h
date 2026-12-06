// Settings the player changes while the game runs (the in-game menu beside the game, host/overlay.h): read by the renderer and
// the presenter at the moment they use them, instead of once at the start from an environment variable. -1: not set live, the
// run's own setting (its environment variable) stands.
#pragma once
#include <atomic>
#include <functional>

namespace live_flags {
inline std::atomic<int> distance_blur{-1};      // The depth of field's strength in percent of the game's (0 to 100).
inline std::atomic<int> outline{-1};            // The HD outline (the native pass "ink-edges"): 1 on, 0 off.
inline std::atomic<int> variable_refresh{-1};   // Variable refresh rate: 1 on, 0 off.
inline std::atomic<int> smooth_filter{-1};      // The picture always filtered when stretched: 1 yes, 0 as the stretch requires.
inline std::atomic<int> low_input_lag{-1};
inline std::atomic<int> edge_filter{-1};        // The edge filter on the finished picture: 0 off, 1 light, 2 strong.
inline std::atomic<int> sharp_stage_blur{-1};   // The stage's blur layers read per sample (smooth, not in game-pixel blocks): 1 on, 0 off.
inline std::atomic<bool> pause_page_active{false}; // One of the port's pages in the game's pause menu is open (probe/pause_settings.h): Cross, Left
                                                    // and Right are then the port's, not the game's.
inline std::atomic<unsigned> page_edges{0};         // Pressed since the page code last looked: 1 Cross, 2 Left, 4 Right (set while a page is open).
inline std::atomic<bool> open_overlay{false};
inline std::atomic<bool> menu_open{false};          // The in-game menu is open (with the game going on behind it or standing still).       // The port's own settings menu is asked for (a page's "Advanced settings").
inline std::atomic<bool> modified_disc{false}; // The disc is the modified (DX) one: no HD textures (set at the start).
inline std::atomic<unsigned> pictures_between{1}; // The in-between pictures drawn between two of the game's: 1 (60 a second), 2 (90), 3 (120); read as a frame begins.
inline std::atomic<int> sixty_fps{-1};         // 60 fps battles: 1 on, 0 off (-1: none asked yet); the second renderer starts or ends at a flip.
inline std::atomic<unsigned> super_sampling{0}; // The internal resolution asked for while the game runs (1, 2, 4, 8, 16; 0: none): applied at a flip.
inline std::atomic<int> struggle_power{-1};     // What a press of Square is worth in a beam struggle, in percent of the original port's value.      // Low input lag: 1 on, 0 off.
// Run after every change of the settings, on the game's thread between fields: the places that cannot read a flag (the
// widescreen patch in guest memory, the native passes, fast loading) are brought up to date there.
inline std::function<void()> changed;
}
