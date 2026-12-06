# Mods over the retail disc: the plan

The user's idea (2026-12-05): make the game as if it were current: what the DX mod does, fixes to stages, ambience, techniques,
polish, and later new sagas (Dragon Ball Super and others). All of it as **mods of files over the player's own retail disc**, never a
modified ISO, so that nothing of the game is distributed and each part can be switched on or off.

**The only disc the port accepts is the retail one** (SLUS-21441). The DX disc stops being a disc of its own: it becomes a mod (step 2) over
the retail disc. A mod's manifest names the disc it was made for (the retail one), and the port checks the executable's hash as it does now.

**Regions:** USA NTSC-U only, as the base (decided 2026-12-05). The port runs code translated from one executable, and the mods point to
files and positions of that disc, so another region (PAL, Japan) would need its own translated executable and its own mod packages: possible
later, not planned. A mod's manifest names the disc it is for (`SLUS-21441`).

The port runs the retail game's code (recompiled), so a mod is data: files of the disc replaced, or bytes of them changed. Changes of
the game's code are out of reach.

## Order of work

1. **The mod loader** (first).
   - A `mods` folder next to `data`: each mod a folder with a manifest (name, author, version, description, the files it replaces by
     their path on the disc, and byte patches: file, offset, old bytes, new bytes).
   - The disc layer (the port's own, `services/devices/disc_metadata.h` and the native file requests) serves a mod's file when the game
     asks for that path, else the disc's; byte patches are applied to a file as it is read (the way Bomber D'fiX writes into the ISO).
   - The settings tab "Mods" (locked now): the list of mods found, each switched on or off, the order they apply in, conflicts shown
     (two mods changing the same file or bytes), applied from the next start.
   - Check: the lab (tools/dx/lab.py) with a mod on and off, pictures and a diff of the file served.
   - First mod to try it: one of Bomber D'fiX's patches (for instance "Fix Overlapping Z-Item Names") applied on the retail disc.

2. **DX as a mod over the retail disc.**
   - A tool that compares the retail ISO with the DX ISO (both the player's own) and writes the files that differ as a mod package;
     the package holds only what DX changes, not the retail data it leaves alone. Where the files are archives (PAK) with parts, the
     package should name the parts.
   - Split it into optional parts when the differences can be told apart (characters and costumes, stage changes, text, combat data...).
   - Credit and permission: the DX mod is Deelseton's work; a package to hand out needs their word. Until then the tool is for the
     player's own discs and the package stays local.
   - The code differences of DX (its changed `SLUS_214.41`) are not applied: the port runs the retail code. What depends on them is listed.

3. **Our own improvements, in layers.**
   - Fixes to stages and ambience, techniques (costs, skill lists, effects), polish of texts and menus: data files, each a mod that
     can be switched off.
   - Tools to read and write the game's formats (PAK archives, skill lists, parameter tables, text banks): first what Bomber D'fiX and the
     decompiled code show.

4. **More room: slots** (to study once the loader works).
   - Characters, costumes, stages, sagas, tournaments, the ultimate battle (the battle tower and its kin): the tables are fixed in size in
     the game's data and in its code, and the save file's structure follows them.
   - To find out for each: where the table is, who reads it, what depends on its size (save data, menus, the loading of the character's
     files), and whether making it bigger can be done by moving the table (as the port moves the pause menus' rows) or only by
     rewriting the code that reads it (not possible). Each slot kind an experiment with the lab's pictures and RAM dumps.
   - Saves: a bigger table may need a bigger save; the port's memory card is a folder, so a wider save file is possible, but a save made
     with the extra slots could not be used without the mod.

5. **New sagas** (last, lowest priority).
   - Scripts of each part, maps or scenes, prepared battles, voices, characters with models and animations. Content, not engine work;
     material of other authors needs their permission.
   - Start by extending a saga that exists; a new one only once the formats are understood and the slots (4) make room.

## Saves: backups before anything changes (the user, 2026-12-05)

- The player's own DX save is kept safe before the work that could touch saves (the loader's first tests, the DX conversion, wider tables):
  **a copy of `saves` was made on 2026-12-05** (`BT2-saves-backup/DX-2026-12-05_03-08` on the desktop, a 16 KB save file and its icon files).
- Every step that changes how saves are read or written (the DX mod, more slots) starts by copying `saves` to a dated folder and says where.
- The port keeps a copy of the save when a mod set changes (a folder per mod set), so going back to the previous set returns the previous save.
- To study: what a DX save holds that a retail-with-DX-mod save would need (character and costume tables, unlocked items), and whether the
  DX save loads as it is under the mod set that rebuilds DX.

## What each step needs from the port

- A way to see inside the disc's files from the lab (list, extract) and the dumps' decoders: part of step 1.
- Format notes kept in `docs/` as they are found.
