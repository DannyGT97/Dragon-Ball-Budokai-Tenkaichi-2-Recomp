// Costumes mods add (docs/plans/mods/ROSTER_PLAN.md): the count of costumes the select screen offers a fighter (0x24B6C8) is the
// smaller of the record's count and 2 plus the save's four costume unlocks, and 2 for any fighter above 130. A mod's `costumes.txt`
// ("<fighter> <costumes>" a line) gives the fighters it adds costumes to (the packs and the record's count are archive entries of the
// mod, tools/mods/add_costumes.py): those are offered whatever the save's unlocks.
#pragma once

class EeRuntime;

namespace mod_costumes {
// Whether the mods (BT2_MODS) have a costumes.txt with a fighter in it.
bool modsAddCostumes();
// Installs the count above when the game's code is the expected one. Returns whether it did.
bool install(EeRuntime& runtime);
}
