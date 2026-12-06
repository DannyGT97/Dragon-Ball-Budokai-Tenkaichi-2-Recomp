# Mods

The user's request (2026-12-05): mods in the settings' Mods tab, tried with the DX mod's files on the retail disc.

## What a mod is

A folder `data/mods/<name>/` next to the program, holding files at their path on the game's disc (`DATA/ZS2US_1.AFS`, ...). The
mods chosen in Settings > Mods replace those files of the disc the game reads; the disc image itself is never changed. A file the
disc does not have is added (the game finds it by name). A mod may carry a `mod.txt` (its name and a line about it).

## How the port serves them (`runtime/services/devices/disc_mods.h`)

- The game finds its files by name (sceCdSearchFile, FILEIO's open: `DiscMetadata::lookup`) and reads them by sector from where the
  answer put them (CDVD's N-command reads, FILEIO's reads: `disc_image::read`).
- Each replaced file is given a place past the disc's end (its own range of sectors, aligned): the name lookup answers that place
  and the mod file's size; reads in that range come from the mod file. Files may be larger or smaller than the disc's: nothing of the
  image moves. Reads of the disc's own sectors are as before.
- Several mods: the later in the list wins for a file both have.
- **Entries of an AFS archive** (2026-12-06): a folder named as the archive (`DATA/ZS2US_2.AFS/`) holds files named by the entry's
  index (`2170_progress_chara_param.dat`); such a file replaces the entry, and one ending in `.patch` changes bytes of it (lines
  `<offset> <hex bytes>`, `#` comments), after any replacement, in the mods' order. The archive is rebuilt when the game looks it up:
  its entries one after another from 2048-byte boundaries (the game's CRI file system finds an entry by adding up the sizes before
  it), then the names table, from the disc's (or a mod's whole) archive and the mods' bytes. Details: [ROSTER_PLAN.md](ROSTER_PLAN.md).
- Executables (`SLUS_214.41`, `*.ELF`, `*.IRX`) are left out with a note: the game's code is the retail disc's, recompiled; a mod's
  code changes cannot apply (the same holds for the DX disc itself).

## Setting and start

- Setting `mods` (the chosen folder names, in order), Settings > Mods: one line per folder found, on or off; from the next start.
- The game program passes them as `BT2_MODS=<folder>;<folder>` (absolute paths); tool runs set it themselves.
- The debug log and run.log list each mod's files and their places.

## Tools

- `tools/mods/compare_discs.py <base.iso> <modified.iso> [--extract <folder>]`: the files a modified disc changes, and those files
  written as a mod folder. The DX V1.04 disc against the retail one: 4 files changed (`DATA/ZS2US_1.AFS`, `DATA/ZS2US_2.AFS`
  (+360 MB), `DATA/ZS2USED.SFD`, `SLUS_214.41`), none added or removed.

## Checks (built 2026-12-05)

- `bt2-disc-mods-tests` (ctest `disc-mods`): a file both mods have (the later wins), its place past the disc's end, its bytes and
  the zeros after them, a file the disc lacks found by name in any case, the executable left out and logged, the disc's own sectors;
  archive entries replaced and patched (2026-12-06).
- The DX mod (`DATA/ZS2USED.SFD`, `DATA/ZS2US_1.AFS`, `DATA/ZS2US_2.AFS`, extracted with `compare_discs.py`) on the retail disc
  against the DX disc, the CPU fight headless at flips 300, 700 and 1,000: identical pictures (0 pixels differ; the retail disc alone
  differs in 99%). `work/modtest/side-*.png`: retail, retail with the mod, DX.
- Not checked: the Mods tab in play (choosing the DX folder, the next start).

## Not done

- Anisotropic filtering was asked for at the same time and left out: the game uses no mipmaps (TEX1's MXL is 0 in all 8,834 textured
  draws of a fight frame), and paraLLEl-GS takes the level of detail from the PS2's formula, so it would change nothing.

## The DX mod, entry by entry (2026-12-05)

The user's aim: the DX mod's fresh look (skins, the adventure mode's changed stages) on the original game, everything else original:
no slot taken by another character, no changed technique. `tools/mods/compare_afs.py` compares the archives entry by entry
(work/dxanalysis/, local):

- **No entry is added or removed** (`ZS2US_1.AFS` 13,234, `ZS2US_2.AFS` 32,245 on both discs): the DX edits entries in place.
  The retail disc's names table is truncated (`GSC-A-00`); the DX's names (`GSC_000_Saiyan_00A.gsc`, `Raditz_1p.pak`) name them.
- **A costume pack** (`<character>_<n>p.pak`, 250 parts): 0 to 11 the model, its textures and faces; 1 the skeleton (the same on
  both discs in every pack checked); 17 to 24, 32, 248 and 249 the character's parameters; 40 to 47 the move list's texts in eight
  languages (47 English); 48 to 247 the voices' lip movements. Beside the packs, each character has `anm.pak` (animations),
  `eff.pak` (effects), `anm_gsc.pak` and its voices.
- **The DX changes the game, not only its look:** 31 costume packs hold another character than the retail disc's (the Great Ape's
  slot holds a Goku: Howl, Sleep, Chou Makouhou -> Solar Flare, Kaio-ken, Kamehameha; GT Goku, Celipa, Future Gohan likewise);
  302 packs have changed moves (Raditz's Blast 2 "Full Power Energy Blast Volley" -> "Double Sunday", Nappa's ultimate "Chou
  Makouhou" -> "Bomber DX", Goku's "Kaio-ken" -> "Instant Transmission"); the parameters, animations and effects of nearly every
  character changed. `work/dxanalysis/moves.txt` lists them.
- **The adventure mode:** 670 of its 760 battle scripts (`GSC_*.gsc`, chunks GSC/GSHD/GSCD/GSAC) differ, most by a few bytes;
  which field is the stage and which the opponent is not decoded yet.

## A cosmetic DX mod

The user's rules and the steps: [DX_MOD_PLAN.md](DX_MOD_PLAN.md). The proposal as first written:

1. **Skins:** a `ZS2US_2.AFS` that is the retail one with, in each costume pack whose character is the same (not one of the 31) and
   whose skeleton is the same, the DX's parts 0 to 11 (model, textures, faces); the retail parameters, move texts, lip movements,
   animations, effects and voices kept.
2. **The adventure's stages:** the battle scripts' fields decoded (the game's reading code, and the diffs), then only the stage field
   taken from the DX's scripts; opponents kept (a DX opponent may be a repurposed slot).
3. Optional, separate: the DX's menus, logo and films (`Menu.pak`, `Demo_EN.pak`, `ZS2USED.SFD`), the voice fixes.
