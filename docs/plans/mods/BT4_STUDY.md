# BT4 characters in a BT4-Mod (study)

The user's aim (2026-12-06, step 5 of the order of work in [the handoff](../../progress/ACTIVE_PASS.md)): study the characters of a *Budokai Tenkaichi 4* modded disc (the user's
local image `SLUS_219.78.DBZBT4B14REV2ENG.iso`, "B14 REV2", not kept in the repository) for a separate BT4-Mod that adds them to the port, never replacing
anyone ([adding fighters](../../guides/ADDING_FIGHTERS.md)). Read-only so far; nothing of the disc is copied here.

## First look (2026-12-07, `tools/mods/bt4_inventory.py`)

- **Files** (ISO9660, 31): the executable `SLUS_219.78` (2,115,696 bytes), `BIN/DBZ4.BIN` and `BIN/DBZP.BIN` (overlays), the archives
  `DATA/PZS4US0.AFS` (1.2 GB), `PZS4US1.AFS` (2.1 GB), `PZS4US2.AFS` (1.7 GB), `PZS4US3.AFS` (0.7 GB), the list `PZS4US.DIR` (names the three first archives, the
  opening and ending films `zs4usop.pss`, `zs4used.pss` and their sound), and the same IOP modules (`IRX/`) as BT2 (CRI, SOUNDS, MCMAN, ...).
- **The archives are not BT2's AFS**: BT2's `ZS2US_*.AFS` start with the magic `AFS\0`, an entry table and a names table (`tools/mods/compare_afs.py`). The BT4 files `PZS4US0.AFS`
  and `PZS4US1.AFS` start with the words `1, 8, 0x20, 1, 0, ...` and `PZS4US2.AFS` with `1, 8, 0x10, 8, ...`; `PZS4US3.AFS` starts with `80 00 00 24 03 12 04 01`
  and `(c)CRI` a few bytes on, an ADX sound stream, not an archive. The container format of the first three is to be decoded before any character file can be listed.
- **Consequences for the mod**: the mod loader replaces entries of a BT2 archive by index (`DATA/<archive>.AFS/<index>_...`); a BT4 character cannot be added until its files
  (model, textures, animations, effects, voices) are found in these containers and brought into BT2's file layout (the nine files of a fighter, `ADDING_FIGHTERS.md`).
  BT4's models and move formats are not BT2's, so each file needs a converter or has to be found to be the same format; the BT3 and BT4 character formats are not documented
  in this repository.

## Second look (2026-12-07)

The first 4 KB of `PZS4US0.AFS` and `PZS4US2.AFS` is not a table of entries: from word 20 on it holds PS2 graphics packets (GIF tags `0x10000000`, `0x50000207`, `0x8003`, then
pixel data), so the archives are plain concatenated data with no index of their own; the index of files (offset and size per entry, as the BT3 releases keep it) is most likely in the
executable or in `BIN/DBZ4.BIN`, with `PZS4US.DIR` only naming the three archives. Next step: find the table in `SLUS_219.78` or `DBZ4.BIN` (a list of 8-byte pairs whose
offsets are sector multiples and rise towards the archive's size), then list the entries.

## Next

1. Decode the container header of `PZS4US0.AFS` (the first words suggest a count and offsets, perhaps a directory of 8-byte entries) and list its entries.
2. Find the character files by name or by size patterns, and compare one fighter's files with a BT2 fighter's nine.
3. Decide, fighter by fighter, whether the formats allow a conversion; if not, the study ends with the list of what BT4 has that BT2 lacks, for the user to choose from.
