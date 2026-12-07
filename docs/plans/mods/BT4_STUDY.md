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
- **The index was found afterwards** (the next sections); the paragraph that stood here (no table in the executable, the overlays or the archives' ends) was wrong: it is in `BIN/DBZ4.BIN`.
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

## How a character's files are found (2026-12-07, read from the game's own code)

The most reliable way to locate every file of every character, and the one to repeat for anything else the port needs: **read the loader in `SLUS_219.78`** instead of guessing from sizes. A small
MIPS reader (opcode decoding only, local scratch in `work/bt4/probe/dis.py`) was enough; the ELF's code segment starts at file offset 0x1000, virtual 0x100000. What the code says:

| Piece | Where in the code | Result |
| --- | --- | --- |
| Global id to archive | `0x19bdc4` | id <= 0 or id >= 0x10CC0: archive 0; 1 to 0xD47: archive 1; 0xD48 to 0x10CBF: archive 2 |
| Global id to index | `0x19be04` | archive 0: id - 0x10CC0; archive 1: id - 1; archive 2: id - 0xD48 (archive 3 is never read by id: streamed) |
| Fighter file helper | `0x26bdfc(character, costume, second set)` with `0x26bd98` | id = `0x1612 + 2 * (N of every character before) + costume`, plus `N of this character` for the second set; `N = 0x25d468(character)` |
| Costume count N | `0x25d468` | u16 at +40 of the 60-byte record `character`, in the table of `PZS4US1` entry 8 (**records from offset 0x20**, 250 of them; the first four bytes at +44 are the forms). *Corrected 2026-12-07: the first version of this study read the table from offset 4 and was misaligned.* |
| Sound bank of a costume | loader at `0x127940` to `0x127954` | id = `0x590 + 10 * character + costume` (archive 1 entries `0x58F + ...`; the files are `SCEIVers/Head/Sequ` banks: three parts, 26 to 40 sectors) |
| Voice bank | `0x19bd88`, called from `0x127990` | id `0x1D012 + character`, or `0x1D10C + character` with the save's voice flag: archive 0 entries `50002 + c` and `50252 + c` |
| Per-side file | `0x127a24` | id `0xD48 + 2 * character + side`: archive 2 entries 0 to 499 (the one-part 4 KB paks) |
| Battle object | `0x1276f4` | id `0xC1C + n` (BT3's formula too) |
| Skill text | found by its text, not by the loader | archive 2 entry `1005 + character` |

`tools/mods/bt4_character.py <iso> <character> [--extract <folder>]` applies these and lists a character's entries. For Goku (End), character 3: **5 costumes**; sound banks archive 1 entries 1,453 to
1,462; **model packs archive 2 entries 2,282 to 2,286 (first set) and 2,287 to 2,291 (second set)**: 52-part packs of 327 to 421 sectors each (part 1 the skeleton, 10,240 bytes, identical in every pack; part 2 the
model, about 320 KB; parts 3 to 8 about 26 KB; parts 11 and 25 the same blob, 130 to 170 KB); voice bank archive 0 entry 50,255 (142 sectors; 50,005 is an empty placeholder); skill text archive 2 entry 1,008. His forms'
packs: character 4 (Super Saiyan) starts at 2,292, character 5 at 2,304 and character 6 at 2,316, each N = 6, 6 and 7 (first set N, second set N). Characters 59 and 122 follow from the same call.
Checked: every block's packs have 52 parts and similar sizes (characters 1 to 24 all consistent, only character 0's first set has 7-part packs, and characters 25 and 26 each have one pack with a different header word).

What is **not** known yet: what the second set is (a variant of each costume: battle versus story, or the damaged model), the costume that is which (the user can say, from a picture), and the loader of the animations, effects
and battle scripts (BT3's `0x598 + 10n` and `0x1FF + n`, `0x1276f4` for objects): each is found the same way, by reading its caller.

### Method for porting any character, most reliable first

1. **List by the game's formulas** (`bt4_character.py`): never by names or by size patterns, so a character with a different number of costumes is placed right. Done for the file classes above.
2. **For each remaining file class, read the loader**: search the executable for the class's constants (a `bt4_ids`-style scan of `addiu`/`ori` immediates, as in the notes above), disassemble the caller, write its formula in the table. Next
   classes: animations, effects, the battle scripts and the AI, the faces, the roster and transformation tables (the forms: `PZS4US1` entry 8, records of 60 bytes, the four form bytes next to the `06 00 00 00` marker).
3. **Cross-check the formula against the data** (the property it implies must hold: here, every block of N packs has one part count, and the first set of character 0 is the odd one).
4. **Compare with BT2's file of the same class** part by part (the nine files of `ADDING_FIGHTERS.md`): header, part sizes, the fields BT2's code reads; write down which parts match as they are, which need a conversion, which BT2 lacks.
5. **Check it by eye with the user** (a saved picture under `work/`) before building a mod, and by the game's own code on the BT2 side (a headless fight with the file in place, `ADDING_FIGHTERS.md` "Check").
6. A dynamic check with an emulator (the file reads of a real fight, logging the sector of each read and mapping it back with `bt4_index.py`) would be the strongest confirmation, but no emulator is installed here and this
   machine has no PCSX2 capture left; the static reading above gave the same result without one.

## First comparison: BT4 Goku's pack against BT2's (2026-12-07)

BT2's Goku (End) and his three Super Saiyan forms are fighters 0 to 3 (`ZS2US_2.AFS` entry 30985 + 9 x fighter + costume; BT2 packs: 250 parts, a table of 1,024 bytes, 238 of them non-empty). BT4 Goku (character 3, `PZS4US2` 2,282): 52 parts, 14 non-empty.
Compared on BT2 fighter 0 costume 0 against BT4 character 3 costume 0 (and others), by header and size; "same" means byte for byte:

| BT2 part (size) | BT4 part (size) | Relation |
| --- | --- | --- |
| 1 (10,240) | 1 (10,240) | **Identical**, in all of BT4's packs of Goku and in BT2 fighters 0, 1, 2, 3, 51, 65, 66 and 98 (Goku's forms and others): the skeleton / bone table is the same data |
| 2 (312,768): header `0, 0x50, 0, 0`, then four floats (a sphere or box), flags `0xa0041` | 2 (324,144): header `"pmdl"`, 1, 0x44, 1, 0, 0, then **the same four floats** (8 bytes later), a bone list `0b 18 00 0e 0e 09 07 01` where BT2 has flags | The model: the same family, **not the same header**; the body has to be compared before it is converted |
| 6 to 11 (six parts, 25,984 to 28,224) | 3 to 8 (six parts, 22,400 to 28,032) | Same shape: both start `xx 06 00 60 00 00 00 00 00 80 05 6c 01 00 00 00 ...` (a VIF/GIF packet header; only the first count differs): the same display-list / effect data format |
| 3 and 4 (127,808 each: a pak of 32 images, header `0x20, 8, 0x1ce, 0x1a`) | 11 and 25 (127,232 to 170,624, equal pair: a pak of 25 images, header `0x19, 8, 0x208, 0x10`) | The same texture pak format (count, 8, ...), BT4 with fewer images; the pair is equal in both games |
| 5 (17,216: a pak of 2) and 0 (10,944: a pak of 8) | 12, 13, 14 (8,640 to 17,216: a pak of 1) | Same texture pak family (face pictures?), different counts |
| 17 (384 bytes): `01 02 03 ff` (the forms), then bytes whose byte 61 is the character | empty | **BT4 does not keep this in the pack**: its forms are in the 60-byte records of `PZS4US1` entry 8, the character is its index |
| 18 to 249 (about 220 parts: moves, cameras, 64 and 128 byte tables, an 17,088-byte part 248) | absent | BT4's pack holds only the model, textures and skeleton; the moves, animations, effects and battle data live elsewhere (the loader of those classes is not read yet) |
| none | 22 (896: `4f 50 ... 5a` then floats), 51 (about 8 to 18 KB: UTF-16 text `!F$0...` skill and ability names) | BT4 keeps the costume's skill names here |

**What it means for the port.** The skeleton is the same data, so BT2's Goku animations and moves fit a BT4 model that uses it: a BT4 Goku can be a **costume of BT2's Goku** (fighters 0 to 3, one per form), the way the DX mod's
extra costumes already work (`add_costumes.py`: the original's pack with another model's parts). The missing piece is **the model's conversion** (BT4's `pmdl` header against BT2's) and the textures'
(a pak format that is the same family): the unknown is only how much of the model's body differs. The BT2 side stays all BT2's (moves, ki, hit data, voices, sound), which is why the first goal is visual.
Not a separate fighter, so no new fighter numbers or roster work for the first test: one costume added to BT2's fighter 0 (and the same model's other forms to fighters 1, 2, 3).

## The model's body and the first test in BT2 (2026-12-07)

**Decision (the user, 2026-12-07): the ported character's name in BT2's selector is "Goku (Súper)"** (not "Goku (Fin)": that is only how this study called BT4's character 3). It is a character of its own (a BT4-Mod, nothing replaced), so it
needs a spare fighter number and the roster work of [ADDING_FIGHTERS](../../guides/ADDING_FIGHTERS.md); the model test below uses a costume slot of BT2's fighter 1 only because it is the quickest way to see the model run.

**The model's body is the same format.** Walking the part 2 of both games as a chain of records (the first word of a record is its size; BT2's start at 0x50, BT4's at 0x90) gives two chains with the same kinds of record in the
same order: 0x40-byte node records (second word = node number << 16) and mesh records (size, kind, `id << 16 | count`, 0; four 16-byte vectors; then the display list at +0x60 starting `xx 06 00 60 00 00 00 00 00 80 05 6c`).
BT4 character 3's costume 1 (`PZS4US2` 2,283) and BT2's fighter 1 costume 1 (entry 30,995) have the same 65 records with the same node numbers; about 40 of them are byte-identical in their headers and 14 in their data (the meshes that do
not change between the two Gokus), the others differ in counts and geometry. The two headers differ: BT2's is 0x50 bytes (the four bounding floats at 0x10, the record count at 0x20, then `a 00 00 b c d 00 00 b c` from 0x22), BT4's
0x90 (`"pmdl"`, version, the record count at 0x08, the floats at 0x18, then `a 00 00 b b' d 00 00` at 0x4C, the header size 0x90 at 0x6C).

**First test** (`tools/mods/bt4_costume.py`, a local mod `data/mods/BT4-test`, a headless Release fight `BT2_START_BATTLE=1:1,0:0,1`, 900 flips, pictures in `work/frames/bt4/`):

| Variant | Result |
| --- | --- |
| BT2's own pack through the tool (control) | runs; the original picture |
| Part 2 = BT4's body behind BT2's header bytes (floats and record count from BT4) | **runs to flip 900; the fighter is drawn with BT4's geometry** (a different hair and torso, still BT2's skeleton and animations), with BT2's textures on it (blotchy: the pictures do not match the new model's UV) |
| The same with the header's `a, b, c, d` bytes from BT4 | stops: `VIF1 DMA data outside RAM` while drawing: those bytes must agree with the texture pak (below) |
| Parts 5 and 6 to 11 from BT4 (with the first row) | run; no visible change |
| Parts 3 and 4 (the texture paks) from BT4 | stop in the palette patch (`0x25CE28`, called from `0x25DA00`): the texture table's layout differs |

**Why the textures stop it** (BT2's code at `0x25CE28` read): the header bytes at 0x24 and 0x25 (BT2 0 and `b`) are a range of texture rows, and `b` equals the number of picture rows of the texture pak (part 3 header word 3 is `c = 2b`). BT2's pak holds `b` picture
rows (row = 0x40 bytes from 0x20: offset, end, size word, ...), then `b` rows with no picture whose second word points at a 0x30-byte block each (a GS setup packet per picture), then the palette blocks (rows of 0x120 bytes): 16 + 16 + 10 = 42.
BT4's pak (character 3, costume 1) holds 17 picture rows and 8 palette rows (25) and **no setup rows**, and its rows have a nonzero word 11 (`0x3c01`, `0x4b02`, ...) where BT2's is 0. So the engine of BT4 builds what BT2 keeps in the pak's second block; a BT2 pack with BT4 pictures needs
**a converted pak**: BT4's picture and palette data in BT2's row layout, with the setup rows made (their content is in BT2's own paks: 0x30 bytes per row, to be decoded), and the header's `b`/`c` set to match.

**The texture pak, solved (2026-12-07, second part of the same pass).** Rows of the pak (0x40 bytes from 0x20, `count` of them, then the data): words 0 and 1 are the picture's start and end **in 4-byte words from the file's start**, word 2 its byte size, word 8 a running offset and word 9 the row's number (BT2's loader recomputes both), words 14 and 15 pointers it
fills in. BT2's pak = `b` picture rows, `b` **scratch rows** (word 9 = n, word 1 = a 0xC0-byte block filled with 0xFF in the file; the game writes a CLUT upload packet into each at load) and the palette rows (`d` of them: the model header's fourth byte). BT4's holds the pictures and the palettes only. The loop at `0x25CE28`
reads the scratch row `b + n` for each picture `n`, so a BT4 pak without them reads past its table. **`bt4_costume.py` now converts**: it inserts the `b` scratch rows (the blocks hold a valid packet copied from a running BT2 fight, `work/bt4/slot_block.bin`: the game rewrites the first 16, and the 17th that BT4's 17 pictures need stays as it is, since 0xFF there stops the VIF), shifts the offsets, clears word 11 and sets the header's word 3 to `2b`; the model header's `b` is the
pak's picture count and `c = 2b`. A BT4 pack without a second texture pak uses the first for both.

**Result** (headless Release fights `1:1 against 0:0`, 900 flips, all checked by eye by me, not yet by the user):

| BT4 | Runs? | Looks like |
| --- | --- | --- |
| character 3, set 0, costumes 2, 3, 4; set 1, costumes 0, 1 | yes | Goku in his orange gi with the Kanji (costume 1), torn clothes (3), a different outfit (set 1); one set 1 costume is a Saiyan-armour look |
| characters 4, 5, 6 and 122, costume 1 | yes | torn-clothes Goku, a black-haired one (character 5), Super Saiyan hair (4 and 6), 122 not visible in the frame (the camera) |
| character 3 costume 0 (set 0), character 59 costume 1 | **no** | their model header has extra nonzero bytes (`0b 18 00 0e 0e 09 17 01`: 0x4D, 0x4E, 0x52, 0x53), a BT4-only feature (an extra sub-model); the tool refuses them for now |

BT2's skeleton and animations move the BT4 model without change; the shading is BT2's. The pictures are in `work/frames/bt4/` (the user's look wanted: which form each character number is, and whether the Goku with the Kanji is "Goku (Súper)" in the base form).

**Not done**: the extended-header models (what bytes 0x4D, 0x4E, 0x52, 0x53 count), the faces (BT2 part 0, BT4 has none in the pack), part 22 and 51 of BT4, hands/eyes and any BT4 part that has no BT2 place (they were mapped by order, with no visible change), the selector name and roster entry "Goku (Súper)", and which costumes BT2's costume menu should show (BT4's characters hold 5 to 8; BT2's mod allows 6).

## Corrections and the playable mod (2026-12-07, evening)

**Corrections to the sections above** (found by looking at pictures and by the user's eye):
1. The character table starts at offset 0x20 of `PZS4US1` entry 8, not 4 (the code adds the pak's first offset). Costume counts then read: character 3 has 6 costumes, 4 has 6, 5 has 6, 6 has 4, 59 has 2, 122 has 3.
2. **A character's model packs are those of the table's record `character + 1`** (`bt4_character.RECORD_SHIFT`): seen with Kaioshin (text character 58, "Potara [Kibito-kai]", rendered by record 59's block) and the base Goku (text character 3 rendered by record 4's block). The forms (record `character`, +44) are not shifted. The loader numbers characters from 1; the texts and form lists from 0.
3. So **Goku (Súper) = characters 3 (base), 4 (Super Saiyan), 5 (Super Saiyan 2), 6 (Super Saiyan 3), 59 (Super Saiyan God), 122 (Super Saiyan God Super Saiyan)**, models at `PZS4US2` 2,306 + ... as `tools/mods/bt4_character.py <iso> <n>` lists (checked by the user's eye on 2026-12-07: base black hair, Super Saiyan, Super Saiyan 3, God, Blue; Super Saiyan 2 checked in another frame).
4. A model's header can carry extra bytes (0x4D, 0x4E, 0x52, 0x53) and a texture pak an unusual header: both are left out, listed by the converter.

**The mod** (`tools/mods/build_bt4_goku_mod.py <bt2.iso> <bt4.iso> data/mods/BT4-Goku`; local, 68 MB, both discs' content): reserve slot "Goku (Súper)" with six fighters 134 to 139 (so **not together with the DX mod**), each BT2's Goku (fighters 0, 1, 2, 3, 3, 3: moves, ki, voices, sounds) with BT4's model and
textures in its five costume packs, the forms renumbered from BT4's lists (base to Super Saiyan, 2, 3, God; and so on), five costumes each (BT4's costumes cycled where a form has fewer). Checked: 30 headless fights (fighters 134 to 139, costumes 0 to 4, `work/bt4/testmod2.log`) all run to flip 620; the select
screen builds with the reserve row (`Reserve slots: 1 slots ... 6 fighters`); the select grid, the name and the transformations were **not** looked at yet.

**Left out for now**: BT4 costumes whose models use a GS CLUT load control the port refuses (`gs_command_sink.cpp:248`, `cld > 1`; the texture-name tracker already models CLD 2 to 5): character 3 and 4 costume 1, character 6 costumes 1 and 2 (one a bad memory access), character 59 costume 1; and the set-1 models (their meaning is not known). Allowing those CLD values in the sink (a runtime change and a Release rebuild) would bring back
the missing costumes; not done, since it changes the game's own exes.

## Next

1. **The user's look** at the contact sheets: which BT4 character and costume is Goku (End)'s base, Super Saiyan, Super Saiyan 2 and 3, God and SSGSS (the text index says 3, 4, 5, 6, 59, 122, but character 5's picture shows black hair: costumes can differ from the form).
2. The extended-header models: read what BT2 does with header bytes after 0x2B (the BT2 header of 0x50 bytes has room), and what BT4's extra values (24, 23, 1 for character 3 costume 0) count.
3. Roster work for "Goku (Súper)" as a new fighter (a spare number, the selector name, icon and big picture, its forms 4, 5, 6, 59, 122 as other spare fighters or as forms of one slot, the record in `progress_chara_param.dat`, voices and sound banks), built from BT2's Goku files (fighters 0 to 3) with BT4's model parts; the files each BT4 form needs are listed by `bt4_character.py`.
4. The animations, effects and battle scripts of BT4 only if something BT4-specific is wanted; the first goal keeps all BT2's moves.
