// Main memory the game never uses, lent to the port's additions: the bottom of the main thread's 1 MB stack (zero in every dump of
// the title, menus, the select screen and fights; the deepest stack seen is a few KB), split so that no two additions overlap.
// 2026-12-06: the reserve slots' icons first went where the pause menus' rows are, and the game failed at a fight's start.
#pragma once
#include <cstdint>

namespace guest_free_memory {
constexpr std::uint32_t pause_menus=0x1F00000,pause_menus_end=0x1F40000;   // probe/pause_settings.cpp: rows, pages, texts.
constexpr std::uint32_t roster=0x1F40000,roster_end=0x1F60000;             // ee/reserve_slots.cpp: new fighters' icons and names.
}
