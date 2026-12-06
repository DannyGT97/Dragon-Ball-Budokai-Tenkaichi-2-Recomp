# Adding a fighter to the roster

How a character from another disc (the DX mod) becomes a new fighter of the original game without replacing any, and every trap met
on the way (2026-12-06, Future Gohan). The findings behind it: [roster plan](../plans/mods/ROSTER_PLAN.md). Read this before adding
the next character; add to it what the next one teaches.

## The steps

1. **Pick a spare number: 134 to 139** (six). The game keeps ten spare fighters, 130 to 139 (`Wii_1` to `Wii_10`: every per-fighter file
   exists, empty). 130 to 133 cannot be used: they are the select list's own values (130 random, 131 the locked "?", 132 the password
   slots' "ABC", 133 the red sign of a reserve slot). The save holds a record for each fighter up to 151, so 134 to 139 all have one
   (the one at 136 reads (3, 1) in a new save and nothing uses it: 136 to 139 were checked in fights and on the select screen).
   **There is no number past 139**: the game's own code reads a fighter number from 140 on as something else (a function of the
   loader takes the costume pack's file as `fighter * 9 + 0xACBB` only below 0x8C, and `fighter * 2 + 0x3B16` above), and the voice packs sit at `0xAC2F + fighter`, which from 140 on is
   the costume packs. Fighter **98** is the original's "Delete Character": in no roster, no save record of its own (its records are
   shared with 97's: `0x25E8 + 4 n` below 98, `0x25E4 + 4 n` from 98 on), a hole where a mod may put a fighter in place
   (`<name>:98=98`, slot `98:...`); the DX's GT Goku is there (it stops the port's graphics: see "Not done yet").
2. **Build the mod with `tools/mods/build_dx_mod.py`** (the one mod `data/mods/DX-Mod`, built from nothing each time: add the fighter to
   its `FIGHTERS` and `SLOTS`), which runs `tools/mods/add_fighters.py` from the modified disc:
   `python tools/mods/add_fighters.py <retail.iso> <dx.iso> data/mods/<name> <Name>:<number>=<spare> [...] --slot <a>:<b>`
   (one `<Name>:<number>=<spare>` per form; `--slot` lists the forms one select slot switches between, in the modified disc's numbers).
   It writes, all as archive entries of the mod (`DATA/ZS2US_2.AFS/<index>_...`):
   - every file of the fighter (6 costume packs, animations, effects, `anm_gsc`, the voice packs, each voice line, the tag pictures:
     213 files) into its spare twin of the same name;
   - each costume pack's character number (part 17, byte 61) changed to the spare's;
   - its record of `progress_chara_param.dat` (entry 2170, 16 bytes a fighter: byte 9 the costumes, bytes 12 to 15 its forms) into the
     spare's, with the forms renumbered;
   - `roster/<spare>.icon`, `.name`, `.img` (the select screen's icon, name and big picture) and `roster.txt` (`slot 134 135`: the
     first number is the slot's fighter, the others its forms, which may be the game's own fighters: `slot 98 75 77`);
   - `costumes.txt` (`<fighter> <costumes>`): the costumes the fighter offers. The game offers 2 for any fighter above 130 and at
     most 2 plus the save's unlocks for the others; `runtime/ee/mod_costumes.cpp` answers with the mod's count whatever the save holds.
3. **Switch the mod on** (Settings > Mods). Its `roster.txt` turns the reserve row on by itself.
4. **Check** headless (`BT2_START_BATTLE=<spare>,15,0`, then the select screen with `BT2_START_SCREEN=30`) **and with a window**
   (off-screen, `--viewer`): some of the port's additions run only in a player's session (below).

## Traps found, and how they are avoided now

| What went wrong | Why | Now |
| --- | --- | --- |
| The game failed as the cursor reached the new row | The row draws each slot's icon; the icons pack had parts 0 to 133 | The runtime adds the new fighters' icons and names to the screen's packs in RAM (their offset tables have room up to 141) |
| A reserve "?" under the cursor failed | The screen loads the big picture as `ZS2US_1.AFS` entry 1387 + the slot's value; past 129 those entries are other files | Reserve slots load the random slot's picture; a new fighter's own picture is expanded in its place (byte pair encoding, `runtime/ee/bpe.h`) |
| Cross on the new fighter opened the password picker | The screen treats every slot from 74 on as a password character | The reserve row goes before the random row and the game patch `reserve_slots` moves the screen's 74 to 81 |
| Cross on an empty reserve slot would choose it | The screen takes the slot under the cursor whatever it holds | Cross is not passed to the game there |
| The fight failed at its start, only in the player's game | The new icons were copied to the free memory the pause menu's extra "Settings" row already used (0x1F00000) | Each addition has its own part of the free memory: `runtime/ee/guest_free_memory.h`. **Add any new user of free memory there** |
| He spoke with another character's voice | The voice lines are `13234 + language base + 100 × character + line`, the character taken from the costume pack (part 17, byte 61), which still named fighter 127 | `add_fighters.py` renumbers it |
| A changed archive entry was read where it had been | The game's CRI file system finds an entry by adding up the sizes before it | The rebuilt archive keeps every entry in order, one after another |
| R3 did not transform him, nor revert (second cause) | A fight reads a pack's part 17: bytes 0 to 3 are the fighters it transforms to (Goku's `01 02 03 ff`; read by 0x23F460 through the fighter's pointer at +0x1530 → +0x958), and the DX's still named 128 and 127, two original fighters | `add_fighters.py` renumbers them to the spare numbers (checked in a fight's RAM: targets `135 ff ff ff`, character 134) |
| R3 did not transform him, nor revert | A transformation needs its target unlocked in the save (0x23D9D0 checks the target's record); the records of 134 and 135 were empty | The runtime unlocks the mods' fighters in the save in RAM (with the two first costumes) when the select screen is set up: records the original game never uses |
| The game failed on returning to the select screen (from a fight, or Triangle and in again) | The screen loads its packs again at the same address, and the extension was remembered as done; a pack's table entry past its last part is not zero but its end | The extension is checked by the entry it wrote (`reserve_slots.cpp`, `extendPacks`). **Test every addition on a second visit to the screen**: `BT2_START_SCREEN=30`, Triangle, Cross, Cross, then the row |
| Back from a fight, the game failed before the select screen showed | The system structure remembers the slot each side chose (0x3876A4 → +0x390, +0x3A4) and the next screen puts its cursor there: on the new fighter's reserve slot, drawn before the packs hold its icon (a DMA chain with garbage sizes: "VIF1 UNPACK with masking") | The builder sends a remembered slot in the reserve row back to the first. Test with `BT2_RESERVE_SAVED_SLOT=70` (the last chosen slot) and `BT2_RESERVE_KEEP_SAVED_SLOT=1` to see it fail |
| The new fighter's animations were not found | The DX's names table has typos in a fighter's nine files (Wii_8's animations named `Wii_9_anm.pak`) | The nine files at `30985 + 9 n + k` are found by position, not by name |
| Only 2 costumes offered to a fighter with 6 | The count function (0x24B6C8) returns 2 for any fighter above 130 and at most 2 plus the save's four unlock flags for the others | `mod_costumes.cpp` answers `costumes.txt`'s count for the fighters a mod lists |

Also learned: a test without a window does not install the pause menu's "Settings" row (`probe/pause_settings.cpp`); a failure in a
player's session can be read live with `tools/perf/thread_stacks.py`, and its log names the failing address and the last guest call.

## Reading a hung game

`python tools/perf/thread_stacks.py <pid>` shows its threads; the guest's RAM can be copied from the process (scan its memory for
the 32 MB block holding the game's code at 0x100000 whose save pointer at 0x387F2C is not zero: there are two copies) and read like
a `BT2_RAM_DUMP`. The failing DMA chain: `vif1_blocked_tag` and `vif1_blocked_tadr` in `user/last-run.json`; a chain naming the
icons pack with sizes of hundreds of KB was the sign above.

## Logs to read when something fails

`user/last-run.log` (and `events.log` of the debug log, with the setting on) carry, for the reserve slots: the screen being built
(state address, packs), each time its packs are extended (and the addresses before), the unlocks in the save, each picture asked and
expanded (slot, side), the screen going live and leaving, and in the debug log the cursor's every move with the slot under it. A
failed run ends with the address of the bad access and the last guest call; a hung one is read live with
`tools/perf/thread_stacks.py <pid>`. A failure after a fight: compare the "select screen built / extending the packs" lines of the
second visit with the first's.

Costumes and fights (`runtime/ee/mod_costumes.cpp`): `Mod costumes: fighter N offers M costumes (the game's answer: K)` the first time
the select screen asks for a fighter, and `Fight: side 0 loads fighter F, costume C (pack entry E)` for each side of every fight (the
costume pack is entry E of `ZS2US_2.AFS`: the mod's file `<E - 13234>_...`), so a failure after it names the fighter and the costume.
`GS: a write to register ... ignored` marks a model with a write to an address that is no GS register (harmless). A failed DMA names its
tag: `VIF1 DMA data outside RAM (tag at ..., data at ...)`.

## Confirmed by the user (2026-12-06)

Future Gohan as fighters 134 and 135 works in the user's game: choosing him, fights, his voices, the transformation with R3 and
back, R2 + Circle (the same renumbering of his pack's part 17), and returning to the select screen after a fight.

## The DX's other characters, and its costumes (2026-12-06)

`tools/mods/build_dx_mod.py` builds the one mod: Raditz and Nappa whole from the DX (their moves, models, voices), Future Gohan (134,
135), Goku (Early) (136), Goku (Mid) (137, 138: one slot, the form is the second), Fasha (139) and GT Goku (98) as new fighters in reserve slots, and
the DX's extra costumes. Checked headless: the select screen with the reserve row (icons, names, pictures), a fight of each new fighter
against Nappa (Goku (Mid)'s second form is Super Saiyan), `Mod costumes: ... offers N costumes` in the log.

- **Costumes** (`tools/mods/add_costumes.py`): the DX raises the costume count of 57 fighters (Kid Gohan 3 to 6). For each costume past
  the original's count, the original's first costume pack takes the DX's parts 0 to 11 (model, textures, faces) when the skeleton
  (part 1) is the same: parameters, move names, animations, effects and voices stay the original's, so he plays as in the original.
  The costumes are numbered one after another (a costume on another skeleton is left out: Vegeta's 3rd to 6th, Majin Vegeta's,
  Vegeta (Early)'s 4th). 118 packs; the count goes in the record (byte 9 of entry 2170) and `costumes.txt`; whatever the save's
  unlocks, all of a fighter's costumes are offered (the original's third included).
- **GT Goku (98)**: its model has a write to register 0xD0 in its display list; the console's GS ignores a write to an address that is no
  register and the port stopped on it. The port now ignores it too (one line in the log: `GS: a write to register 0xd0 ... ignored`).
  He fights (Kamehameha, the kid with a tail) and has a slot, `98 75 77`.
- **Helper fighters 130 to 133** (the user's crash in GT Goku's rush attack): the DX keeps real models in the original's placeholder fighters
  130 to 133 (`Wii_1` to `Wii_4`), and a DX move loads one of them mid-fight (GT Goku's parameters name 131, 133 and 130: part 23 byte 174, part
  22 bytes 168 and 190). In the original they are 30 KB placeholders: the game failed in the relocation of a pack's parts (`FUN_00286568`,
  pc 0x2865A4, a bad address). Read from the hung game's RAM: three packs loaded, GT Goku's, the opponent's and a 31,552-byte one naming
  character 131. `--helper 130..133` takes their nine files and two voice packs whole (not their voice lines: the DX's table gives them sizes of a
  gigabyte). Not confirmed by the user yet. Any other fighter whose parameters name 130 to 133 needs the same.
- **Fighter numbers**: the DX replaces 98, 107, 108, 109, 121, 127, 128 of the original. 107, 108, 109, 121 are the Great Apes of
  Raditz, Nappa, Bardock and Turles (their records name them as forms: byte 12), so they stay; Raditz and Nappa are taken whole from the
  DX (their forms in the record stay the original's).

## Not done yet

- **Costumes that stop the port** (2026-12-06, in the run of every added costume, one fight each): a few DX models make the game's
  display list name a bad address (`VIF1 DMA data outside RAM (tag at 0x542750: id 3, 5 quadwords, data at 0x7878780...)`: Raditz's 5th
  costume, Android 18's 6th). The DX's code is the original's (9 bytes differ, none code), so the cause is in the port, not found yet;
  those costumes are left out of the mod (`build_dx_mod.py`'s DROP list) until it is.

- **Evolution Z and Custom** do not show the added characters (the customization screens have their own lists).
- **The battle screen's portrait** of the new fighter is another fighter's.
- **The adventure mode** where the DX uses the new fighters (the battle scripts' format is not decoded).
