// "Settings" in the game's own pause menus (the user, 2026-12-05), drawn by the game with its own font, frame, cursor and sounds.
//
// What the game's menu code is (found with the decompiled code, tools/ghidra, and RAM dumps of the lab, tools/dx/lab.py):
//  - A pause menu is a static structure in the game's data {rows, row count, ..., +0x18 the chosen row, +0x1C the window's state (4: open),
//    +0x10 the kind}, and a row is 0x20 bytes: +0 the text's id in two languages (u16s; the message index minus 22; a negative one is an
//    image), +4 the action, +8 a submenu (a structure like this one, opened by Cross, closed by Circle), +0xC a code to run.
//    The window sizes itself from the rows' texts. The game's menu code moves the cursor (Up, Down), opens submenus and closes them.
//  - A text's id goes through function 0x106970 (index -> the message's address in the loaded text bank).
//
// What this does: every pause menu gets one more row, "Settings", that opens a submenu of the port's own pages (Video, Audio, Advanced
// settings); the pages are structures built in free memory, their rows' texts are the port's (function 0x106970 is wrapped: indexes of
// ours give a text in free memory) and show each setting with its value ("V-sync: On"). While a page is open the port keeps Cross, Left and
// Right from the game (host/live_flags.h: pause_page_active) and uses them to change the value of the chosen row (page_edges).
// "Advanced settings" opens the port's full settings menu (open_overlay).
#pragma once
#include "host/settings.h"
#include <atomic>
#include <functional>
class EeRuntime;
namespace pause_settings {
// `settings`: the player's settings now (null without a player); `change`: edits them (applied and saved by the player's session).
// Returns whether the game's pause tables and the text function are the expected ones.
// Called on the game's thread when one of the game's pause menus opens (`true`) and when the last one closes (`false`): the
// in-game menu then shows the picture from before the pause box came up (probe/entry_probe.cpp).
inline std::function<void(bool)> pause_changed;
// Whether the pause menu opened last is open now (the game stands still in its own pause; its music plays on).
inline std::atomic<bool> pause_open{false};
bool install(EeRuntime& runtime,std::function<const Settings*()> settings,std::function<void(const std::function<void(Settings&)>&)> change);
}
