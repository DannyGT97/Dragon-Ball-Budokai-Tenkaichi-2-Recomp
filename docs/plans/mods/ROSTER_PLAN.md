# More costumes and more roster slots

The steps and the traps, for the next character: [adding fighters](../../guides/ADDING_FIGHTERS.md).

The user's request (2026-12-05/06): find the select screen's tables (costumes per character, the grid's slots) in the lab, without a
window, from the code that builds them; then, as a base for new characters and costumes, a test mod giving Kid Gohan one more costume
(a copy of one of his own) and reserve slots after the grid that cannot be chosen ("it may crash: just build the base"). Part of the
DX mod's plan, step 4 ([DX_MOD_PLAN.md](DX_MOD_PLAN.md)).

## What was found (2026-12-06)

The select screen runs in the `DBZP.BIN` overlay (its state at the pointer 0x42BB74); reached headless with `BT2_START_SCREEN=30` and
the pad script `1150:cross,1156:-,1450:cross,1456:-`.

- **The grid's slots: a file of the disc.** `ZS2US_1.AFS` entry 1351 (compressed) holds a 32-part pack; its part 10 is the roster: a
  count (84) and 84 slots of 0x2C bytes: the fighter shown, the count of its forms and up to 9 forms (the fighters the slot switches
  between, e.g. Goku's slot: 7). The overlay's setup (0x4055B8) passes it to the main executable's list builder (0x248708), which
  writes the list the screen shows: a fighter not unlocked as 0x83 (the "?"), the random slot (0x82) and the ten slots after it (0x84,
  "ABC") by the save's flags, the rest of the last row 0x83, and the same list again for the second player (0x1810 bytes on). The
  screen shows one row of 7 per player; the cursor's moves (0x24ADE8, 0x24AEA0, along a row 0x24ACE8, 0x24AD60) pass over slots
  0x83 to 0x85 and over rows with nothing to choose.
- **Costumes per character: a file of the disc too.** `ZS2US_2.AFS` entry 2170, `progress_chara_param.dat`: 140 records of 16 bytes,
  one per fighter, byte 9 the count of costumes (the original: Goku's forms 6, Kid Gohan 3, Piccolo 3, most 2). The count the
  costume choice offers (0x24B6C8) is the smaller of that byte and 2 plus the save's costume unlocks (four flags of the save, each
  adding one: a new save offers 2). Costume `n` is the pack `<character>_<n>p.pak` of `ZS2US_2.AFS`; each character has six, the
  unused ones placeholders (Kid Gohan's 4p to 6p: 528,896 bytes each).
- **The DX mod adds costumes this way:** its `progress_chara_param.dat` raises the counts of 67 fighters (Kid Gohan 3 to 6) and its
  packs fill the placeholders.
- **The game's CRI file system finds an archive's entry by adding up the sizes before it**, not by the table's offsets: a changed
  entry placed after the archive's end was read where it had been. The disc's archives are laid out so (both: no gap).

## Built

- **Archive entries in mods** (`runtime/services/devices/disc_mods.h`, [MODS_PLAN.md](MODS_PLAN.md)): a mod's folder named as the
  archive (`DATA/ZS2US_2.AFS/`) with files named by the entry's index replaces that entry (`31024_Gohan_0_4p.pak`) or changes bytes of
  it (`2170_progress_chara_param.patch`: lines `<offset> <hex bytes>`); several mods may patch one entry. The archive is rebuilt when
  the game looks it up: the entries one after another as the game expects, from the disc's bytes and the mods'.
- **Reserve slots** (`runtime/ee/reserve_slots.h`; the setting "Extra roster slots" in the Mods tab, off by default; tool runs
  `BT2_RESERVE_SLOTS=<rows>[:<marker>]`): a row of 7 slots after the grid's list, for both players (at most 0x86 slots in all: the
  screen's other arrays). Each is 0x85, which the screen draws as a red "no" sign (the icons pack's last of 134), told apart from the
  locked "?" (the user's wish, 2026-12-06). They can be visited and not chosen:
  - the row moves (0x24ADE8, 0x24AEA0) pass over a row with nothing to choose: a reserve row they passed over stops them;
  - the slot's big picture is ZS2US_1.AFS entry 1387 + its value, another kind of file for 0x83..0x85 (the failure below): the
    random slot's (Random_IMG) is loaded instead (the loader 0x100ED0, while the screen's picture load starts on a reserve slot);
  - Cross takes the slot under the cursor as chosen whatever it holds (DBZP 0x407BE0; a slot past 0x4A goes on as the "ABC" slots'
    choice): a pad's Cross is not passed to the game while its side's cursor rests on a reserve slot (`EeRuntime::pad_hidden`).
  The name line reads "Password Character" (the game's text for those values).

## Checks (headless, 2026-12-06)

- `bt2-disc-mods-tests`: an entry replaced (longer, the next entries moved on), one patched by two mods in their order, a patch it
  cannot read and an entry past the count left out and logged, the lookup finding the rebuilt archive.
- The test mod `data/mods/KidGohan-4th-costume` (local: his 1st costume's pack as the 4th, the count patched 3 to 4) on the retail
  disc: at the select screen the record in RAM holds 4 (3 without the mod), read from the rebuilt archive.
  Not seen yet: the 4th costume chosen in a fight (a save with two costume unlocks is needed: a new save offers 2).
- Reserve slots, 1 row: the list holds 91 slots (13 rows). The first try let the cursor stop on the row and the game failed at once
  (VIF1 command not modelled): the screen loaded entry 1387 + 0x83 (`Goku_3_IMG_Mini`) as a big picture. With the picture, Cross and
  marker above: Up from row 0 reaches the reserve row, Right keeps the cursor there, Up goes on to the random slot's row, Down comes
  back and then to row 0 (RAM at each step); Cross on a reserve slot leaves the screen's state as it was (no side chosen); the
  pictures show the red signs and the random picture (`work/roster/w.png`, local).

## New fighters: what a fighter number reaches (2026-12-06)

The user's idea: the DX's Future Gohan as a new fighter in a reserve slot, and in the adventure mode where the DX puts him. In the DX
he takes fighters 127 and 128 (their files renamed `Future_Gohan_0/1`; on the retail disc two others with Galick Gun and Final Flash),
a replacement by the plan's rule; the DX's roster gives him slot 11 alone (127, 128), where the original has six forms.

- **The game has ten spare fighters, 130 to 139:** `ZS2US_2.AFS` holds for each fighter, at fixed places by its number, its 6
  costume packs, `anm`, `eff` and `anm_gsc` (entry 30985 + 9 × fighter + k), its voice packs (US 30845 + fighter, JP likewise), its
  tag pictures and its voice lines (`<name>_5xx_JP.adx`, ...): 213 files for Kid Gohan. For 130 to 139 they are there as `Wii_1` to
  `Wii_10`, empty or placeholders; `progress_chara_param.dat` has their records (2 costumes); the save has unlock records up to 136.
  The DX fills some `Wii_` voice lines with other sounds and some packs, and shows none of them on the select screen.
- **A spare fighter fights:** a test mod (`data/mods/Wii1-test`, local) with Kid Gohan's 213 files copied to `Wii_1`'s and his
  record to 130, a CPU fight of 130 against Nappa (`BT2_START_BATTLE=130,15,0`, the starter now takes 130 to 139): it loads and plays
  to flip 1,050 (pictures: Kid Gohan fighting). Without the voice pack it stopped at flip 11 (an EE syscall the port does not model,
  0x77, after the empty `Wii_1_Voice_US.pak`). The battle screen's portrait is wrong (another table by fighter).
- **What the select screen needs for 130 and up:** its big picture is entry 1387 + fighter of `ZS2US_1.AFS` (130 is `Random_IMG`,
  131 on the small pictures), its icon the icons pack's part (134 parts: 130 to 133 are random, "?", "ABC" and the red sign), its
  name a text by fighter; the roster table (slot list) a part of a compressed pack. The battle's portrait likewise.

## Future Gohan as fighters 134 and 135 (2026-12-06)

The user (after trying the mods): Future Gohan in a spare slot first; if it works, the DX's other characters that replace others
there, then its added costumes, extending the counts without overwriting.

- **Which spare numbers:** 130 to 133 are the select list's own values (130 random, 131 the locked "?", 132 "ABC", 133 the red
  sign): a fighter there could not be told apart. 134 to 136 have the save's unlock records (up to index 151 of 152); 137 to 139
  need another place for theirs.
- **`tools/mods/add_fighters.py`** writes a mod from a modified disc: a fighter's files (named `<name>_...` in the archives' names
  tables) to the spare's twins of the same name, its record of `progress_chara_param.dat` with its forms renumbered. The DX's
  `Future_Gohan_0:127=134 Future_Gohan_1:128=135`: 213 files each (`data/mods/DX-Future-Gohan`, local); his two pictures in
  `ZS2US_1.AFS` (big and small) have no spare twin.
- **He fights:** `BT2_START_BATTLE=134,15,0` with the mod: Future Gohan (his own model) against Nappa to flip 1,050; his move names
  in RAM ("Masenko", "Wild Sense"). The battle screen's portrait is wrong (a table by fighter, not found yet).
- **The select screen fails on him:** a reserve slot holding 134 (an experiment, removed) made the game fail as the cursor reached
  its row (VIF1 command not modelled): the row draws each slot's icon from the icons pack, 134 parts (0 to 133), and part 134 is
  past its end. The icons pack is inside `Versus_US.pak` (`ZS2US_1.AFS` 1350, compressed), loaded with two other packs of 135 parts
  (0x40 bytes each; likely the names), at the screen's state +0x18, +0x1C and +0x20.

## Future Gohan on the select screen (2026-12-06)

- **The reserve row moved before the random slot's row** (index 70; the random and password rows from 77): the screen takes slots
  from 74 on as password characters (Cross opens their own picker; the drawing too), at 0x406E08 and 0x408E80 in the DBZP overlay.
  The game patch `reserve_slots` (config/game_patches.json, runtime/ee/game_patches.cpp) moves those two SLTI immediates to 81;
  `prepare_runtime.py` now also makes an SLTI a patch lists read its immediate from guest memory, and the overlay's code check
  (`EeRuntime::allowOverlayPatchWord`) accepts a listed patch's word. The runtime writes the patch when the screen is set up.
- **A mod's slots and assets:** `roster.txt` (`slot 134 135`: a reserve slot and the forms it switches between) and
  `roster/<fighter>.icon`, `.name`, `.img`, written by `tools/mods/add_fighters.py --slot 127:128` from the DX's `Versus_US.pak`
  (part 0, byte pair encoded: its part 0, encoded again, the icons pack; its part 12 the names) and its big pictures. The encoding
  is Philip Gage's byte pair encoding (`tools/mods/bpe.py`, `runtime/ee/bpe.h`; the game's expander is 0x2B24C8).
- **In RAM:** the icons and names packs' offsets (room after their last part) point to the new fighters' icons and names, copied
  below the main thread's stack (from 0x1F00000 on the retail disc: its first 256 KB of 1 MB; a loaded icon's three pointers set
  the same way in the copy). The big picture: the screen loads the random slot's in its place, and its expansion writes the mod's.
- **Checked headless:** the reserve row shows Future Gohan's icon, his name and big picture; Cross opens Normal/Custom/Evolution Z,
  then his two colours; the opponent is chosen; the fight is Future Gohan against Kid Gohan (pictures `work/roster/h.png`, local).
  Not checked yet: the battle's portrait (likely still another fighter's), his second form's switch in a fight.

## Next

- **The select screen for 134 and up (done above):** the three packs extended in RAM once loaded (their offset tables end before their data:
  room for a few more offsets), each new part's bytes from the DX (its icon and name of fighter 127) in memory the game does not use;
  the big picture (entry 1387 + fighter: past 129 other files) served from the mod in place of the random slot's; then the battle
  portrait. Then a mod's list of the slots it fills (fighter and forms) for the reserve rows.
- **Future Gohan as fighter 130 or 131 (superseded: 134 and 135, above):** the DX's `Future_Gohan_0/1` files (packs, animations, effects, voices) into `Wii_1/2`'s
  places (a mod made by a tool from the DX disc), his records; then the select screen: a slot (a reserve slot holding him), his big
  picture, icon and name (the loader and the icons pack redirected for fighters past 129, or added entries), the battle portrait.
- **The adventure mode:** where the DX's scripts put Future Gohan (fighters 127/128 in its battle scripts), the original's opponent
  there replaced by the new fighter (the user's wish), with step 2's script format.
- The DX's added costumes of the same character (step 1's rule): its packs in the placeholders and its counts, entry by entry.

## The DX's other characters and costumes (2026-12-06)

Done and described in [adding fighters](../../guides/ADDING_FIGHTERS.md): `data/mods/DX-Mod` from `tools/mods/build_dx_mod.py`.

