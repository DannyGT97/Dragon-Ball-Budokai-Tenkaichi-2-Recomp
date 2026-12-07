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

## Third look (2026-12-07)

- **The disc is Budokai Tenkaichi 3's engine, not BT2's**: the volume identifier is `SLUS_21678` (BT3's serial), the executable's strings are BT3's (`host:data/ps2/test/main/...pak`), so a "BT4" fighter is a
  BT3-format fighter. BT2 and BT3 share a lineage, but nothing in this repository says their model, skeleton, animation, move-script and effect formats match.
- **The index was found afterwards** (next section); the paragraph that stood here (no table in the executable, the overlays or the archives' ends) was wrong: it is in `BIN/DBZ4.BIN`.
- **Consequence for "port Goku (End) with every form"**: not possible yet. Steps still missing before any file can be taken: (1) the file index; (2) which files hold Goku's nine; (3) a
  format comparison with BT2's nine files (model, skeleton and animation first, then the move scripts and voices, which are the hard part: BT2's fighter code reads them by BT2's layout). A
  visual-only port (BT3 model and textures on a BT2 skeleton) is the likeliest first goal if the model formats turn out close.

## The file index (2026-12-07, `tools/mods/bt4_index.py`)

**Solved.** The archives have no table of their own; `BIN/DBZ4.BIN` (234,512 bytes) holds one section per archive, in the order `PZS4US0`, `1`, `2`, `3`:

| Offset in the section | Content |
| --- | --- |
| +0x00 | u32 0, u32 `0x120 + 2 x count - 8` (about), u32 file count, u32 file count again |
| +0x10 | the archive's name (`pzs4us0.afs`, zero padded) |
| +0x110 | `count` x u16: each file's size in 2048-byte sectors (0 = absent file) |
| section length | `0x120 + 2 x count`, rounded up to 16 bytes (sections start at 0x0, 0x18BB0, 0x1A760, 0x2A890) |

A file's place is the sum of the sizes before it, from the archive's first sector: files follow one another, each a whole number of sectors, no header, no names. The same id is the
index in the archive. Checked: entries 6 to 50,005 of archive 0 each start with an ADX header at the computed sector, so the offsets are right. The sizes sum to a little **less** than the
archive (archive 0: 587,634 of 589,187 sectors; 1: 1,032,009 of 1,032,683; 2: 826,696 of 827,599; 3: 331,928 of 332,755): the rest is a tail not in the index (not looked at).
`python tools/mods/bt4_index.py <iso> summary | list <archive> [first] [last] | extract <archive> <index> [out]` (`extract` writes under `work/`, ignored by git).

| Archive | Entries (present) | What the entries are (by their first bytes) |
| --- | --- | --- |
| `PZS4US0.AFS` | 50,503 (50,498) | 0 to 4 empty; **6 to 50,005: 50,000 ADX streams, almost surely the voice lines (500 characters x 100 lines, as BT3's `chara * 100 + line`)**; 50,007 to 50,502: 488 paks of 3 parts |
| `PZS4US1.AFS` | 3,400 (3,395) | the BT3 id block (BT3's `1 .. 0xD47` map to index `id - 1`; 3,400 = 0xD48 entries): see below |
| `PZS4US2.AFS` | 32,775 (32,770) | 5 to 504: 500 one-part paks; 755 to 1,004: 250 three-part paks; 1,005 to 1,985: ~1,250 files of another kind; 2,005 to 2,085: 7-part paks; 2,255 to 3,758: ~1,500 52-part paks; 3,821 to 30,004: ~26,200 paks of 0 parts (the first word is 0: another header, not looked at); 30,005 to 32,774: 2,770 ADX |
| `PZS4US3.AFS` | 30,000 (29,995) | ADX streams (26,800) with runs of paks (3,195): 5 to 13,404 ADX; 13,405 to 15,004 pak; 15,005 to 28,404 ADX; 28,405 to 29,999 pak. Probably music and the long streams |

### `PZS4US1.AFS` in detail (the part that matters for a fighter)

- **Model packs: 139 paks of 25 parts (header words `25, 0x80`) at indexes 1,527 to 1,607 and 1,626 to 1,706**, sizes 0.6 to 7 MB; part 0 is the biggest (the model and its textures; the
  first part starts at 0x80, the pak's table is `count` then the parts' offsets). BT2's costume packs have at least 33 parts (part 17 holds the fighter number, the transformation targets,
  part 32 the costume's own data: `ADDING_FIGHTERS.md`), so **BT4's packs are not BT2's layout**.
- Seen with BT3's formula `id = 0x590 + chara * 10 + costume` (index `0x58F + chara * 10 + costume`): characters **10 to 18 and 20 to 28** have the big packs (their costume slots 4 to 9, 0 to 9; a slot of
  1 sector is an empty placeholder), i.e. 18 characters with up to ten costume slots; characters 0 to 8, 30 to 38 and 40 to 64 have only small files (18 to 120 sectors), 90 and up placeholders. So
  **the formula holds in BT4's index** (the same block of ten per character), and a character's costumes are consecutive indexes.
- Indexes 1,723 to 1,806: ~80 files of 40 to 120 sectors in blocks of 10 (BT3's `+4` variant? not checked); 2,074 to 2,323: 250 ADX streams of 1 to 10 MB (music).
- Small paks of 2 to 6 parts at 8, 334 to 337, 447 to 458, 464 to 477, 1,428 to 1,429 and 1,501 to 1,508 (stages' and menus' packs: not looked at). Index 7 is a 0.6 MB 27D-part pak (probably BT3's common file 8).

### BT3 id formulas to test against BT4's index

From [Tenkaichi3Decomp's `docs/systems/files_and_assets.md`](https://github.com/z3xox/Tenkaichi3Decomp) (BT3 only, documentation read, nothing copied; each one **has to be confirmed in BT4's index**: BT4's archives are
laid out differently, e.g. its archive 0 holds the voices that BT3 keeps in archive 2):

| Asset | BT3 global id (archive: id <= 0 `pzs3us0`, 1 to 0xD47 `pzs3us1` index id - 1, from 0xD48 `pzs3us2` index id - 0xD48) |
| --- | --- |
| Fighter parameter file | `8 + chara * 2 + side` |
| Character model | `0x590 + chara * 10 + costume` (+4 for the variant): **confirmed shape in BT4 US1** |
| Character animation files | `0x598 + n * 10`, `0x599 + n * 10` (inferred in BT3) |
| Side voice bank | `0xBDA + chara`, or `0xC7B + chara` with the save's voice flag |
| Character voice line (streamed) | `chara * 100 + line + 0x8D4E`, or `+ 0xCC32` with the voice flag; BT4: probably US0 index `6 + chara * 100 + line` (to check) |
| Battle script | `0x1FF + n`; stage model `0x171 + stage` (split `0x198 + stage`); stage sound `0x14E + stage` |
| Music | `0x10B16 + n` |

BT3's character ids run 0 to 160 (save data), items to 350; BT4's characters 10 to 18 and 20 to 28 have models, so BT4 renumbered or reused slots: **the character number of Goku (End) and each
transformation is not known yet**. BT2 side: a fighter is nine files at `30985 + 9 n + k` of `ZS2US_2.AFS` plus voices (`ADDING_FIGHTERS.md`), and BT2's loader reads each by its own layout.

## Goku (End) found (2026-12-07)

**Goku (End) is character 3; his forms are 4 (Super Saiyan), 5 (Super Saiyan 2), 6 (Super Saiyan 3), 59 (Super Saiyan God) and 122 (Super Saiyan God Super Saiyan).** Two independent sources agree:

1. **The skill texts, `PZS4US2.AFS` entries 1005 to 1165: one per character, index `1005 + character`** (161 entries, characters 0 to 160, UTF-16 text with the game's `!F...` codes; `!F&NNN*CCC<name>` lines
   are the transformations, `NNN` the target character, `CCC` its ki cost; `!F&NNN%0Partner: <name>` the fusion partner). Entry 1008 (character 3) lists: Super Saiyan `004`, Super Saiyan 2 `005`, Super Saiyan God `059`, Super Saiyan
   God Super Saiyan `122`, Potara [Vegito] `051`, Fusion [Gogeta] `085`, Fusion [Gogeta Super Saiyan] `053`; 1009 (character 4): `005`, Super Saiyan 3 `006`, `059`, back to `003`; 1010 (character 5): `006`, `059`, `122`, back `003`.
   (The first search for "Goku" landed on entry 1036 because it names "Partner: Goku (End)": entry 1036 is **Vegeta (End), character 31**, with his own forms 32, 36, 68, 35; do not mistake it.)
2. **The forms' table, `PZS4US1.AFS` entry 8** (a two-part pak, 30,720 bytes; first part at 0x20): one record per character form, each with a `06 00 00 00` word and then the four form numbers.
   At 0x100: `04 05 06 3b` (4, 5, 6, 59: Goku (End)'s forms), then `05 06 3b 7a` (character 4: 5, 6, 59, 122), `06 3b 7a 03` (character 5: 6, 59, 122, back to 3), `3b 7a 03 04` (character 6). This is the equivalent of BT2's
   `progress_chara_param.dat` record (bytes 12 to 15 the forms); the records are 0x38 to 0x40 bytes long, not a fixed 16 (the table is variable: a record's start is found by its `06 00 00 00` or `08 00 00 00` marker).

Other characters seen on the way (character = skill-text index - 1005): 29 Saiyan with Great Ape (probably Raditz or Nappa's slot), 31 Vegeta (End) [32 SS, 36 SS2, 68 SSG, 35 SSGSS], 34 Goku Black (fusion partner Zamasu), 38 Vegeta (GT)
(fusion Gogeta SS4 with "Goku (GT)"), 39 to 40 a Super Saiyan pair, 41 to 43 Trunks forms, 44 to 49 Goten/Trunks/Gotenks, 118 to 154 Kefla's partners. Characters 7 to 10 hold a Super Saiyan 4 line (Goku (GT)?: `008, 009, 010`).

### Where Goku's files might be (not confirmed)

- **`PZS4US1.AFS` indexes `0x58F + 10 * character + costume`** (BT3's formula) are **3-part paks of 36 to 80 KB for character 3** (1453 to 1462: first words `3, 0x40, ...`), too small to be models: most likely the face
  and portrait textures (BT2's `FCE_*.pak`). Characters 10 to 18 and 20 to 28 are the 25-part, 6 MB packs (their meaning is unknown: the characters with Great Ape or Giant forms in the skill texts are 21 to 24 and 29, so
  not those).
- **`PZS4US2.AFS` 2,255 to 3,758: ~1,500 packs of 52 parts**, 0.6 to 0.8 MB each (part 2 about 320 KB, parts 3 to 7 about 25 KB, parts 11 and 25 127,232 bytes, part 51 10 KB; part 17 empty): the likeliest model and costume packs; the
  mapping from (character, costume) to an index is not known (1,504 entries are not 150 x 10; 2,240 to 2,254 are other kinds).
- The form table is in `PZS4US1` entry 8; BT2's equivalent (`progress_chara_param.dat`) is `ZS2US_2.AFS` entry 2170.

## Next

1. **Find character 3's costume packs** among `PZS4US2` 2,255 to 3,758 (look for a part holding the character number, as BT2's part 17 byte 61 does, or one whose bytes list his forms `4 5 6 59 122`), and the same for characters 4, 5, 6, 59 and 122.
   Character 122 has no row in the BT3-formula block of `PZS4US1` (placeholders), so his files may be elsewhere.
2. Compare one 52-part pack's parts with a BT2 costume pack's parts (sizes, headers, GS packet layout); BT2's loader reads its own layout.
3. The animations, effects and voices of character 3 (voices: `PZS4US0` entries `6 + 100 * 3 + line`, to confirm), then compare with BT2's nine files.
4. Decide, form by form, whether a conversion is possible; if not, close the study with the list of what BT4 has that BT2 lacks, for the user to choose from (a visual-only port is the first goal).
