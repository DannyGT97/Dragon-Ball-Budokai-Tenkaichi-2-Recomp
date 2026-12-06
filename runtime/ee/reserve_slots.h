// Reserve slots on the character select screen (docs/plans/mods/ROSTER_PLAN.md): rows of slots after the game's, as the place for
// characters mods will add; they can be visited, not chosen. The setting "Extra roster slots" (Mods tab), BT2_RESERVE_SLOTS for runs.
//
// The grid's list is filled by one function of the main executable (0x248708): from the roster table (84 slots of 0x2C bytes) it writes
// the list the screen shows (a locked fighter as 0x83, the "?"), rounded up to rows of 7, and the same list again 0x1810 bytes on (the
// second player's). The generated function still runs; when the select screen called it (its state at the pointer 0x42BB74, DBZP
// overlay), the rows are added to both lists, each slot `marker`: 0x85 by default, which the screen draws as a red "no" sign (the
// icons pack's last), told apart from the locked "?".
//
// What the game alone would do with them, and what is changed while the screen with reserve slots is up:
// - The cursor's row moves (0x24ADE8, 0x24AEA0) pass over rows with no slot to choose: a reserve row it passed over stops it.
// - The screen loads the slot's big picture as ZS2US_1.AFS entry 1387 + its value; for 0x83..0x85 that is another kind of file and
//   the game failed (VIF1 command not modelled, 2026-12-06): the random slot's picture is loaded instead (the loader 0x100ED0).
// - Cross takes the slot under the cursor as chosen whatever it is: a pad's Cross is not seen while its side's cursor rests on a
//   reserve slot (EeRuntime::pad_hidden).
// Along a row the game's own moves look for a slot to choose and stay put when there is none: a reserve row keeps the cursor.
#pragma once
#include <cstdint>

class EeRuntime;

namespace reserve_slots {
// Whether the mods (BT2_MODS) add fighters in reserve slots (their roster.txt): the slots are then on whatever the setting.
bool modsAddFighters();
// Installs the above when the game's code is the expected one: a row of 7 slots (`rows` above 0). Returns whether it did.
bool install(EeRuntime& runtime,unsigned rows,std::uint32_t marker=0x85);
}
