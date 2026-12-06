# Dragon Ball Z: Budokai Tenkaichi 2 Recomp - additions

This project (https://github.com/DannyGT97/Dragon-Ball-Budokai-Tenkaichi-2-Recomp) is by DannyGT97. It is based on [BT2-Recomp](https://github.com/oric212/BT2-Recomp) by **oric212**, who did the original recompilation, runtime and tooling work it builds on; it keeps the GPL-3.0 license (see `LICENSE`).

## What this project adds to BT2-Recomp

**1. It accepts the DX disc.** The original only accepts the retail USA disc (SLUS-21441): it checks the size and a FNV-1a hash of `SLUS_214.41`. The DX mod keeps the same executable size but has a different hash, so the original rejects it. This project accepts both (`runtime/ee/guest_image.cpp`):

| | size | FNV-1a 64 |
|---|---|---|
| Retail USA | 2675936 | `0xC352CFE3D195477E` |
| DX V1.04 | 2675936 | `0x1038486799C6F54A` |

**2. A tabbed in-game settings menu** (Start + Select, or Escape), drawn over the running game: Video, Effects, Audio, UI, Controls, Misc, Tech. Most video settings apply at once, without restarting: internal resolution (1x, 2x, 4x the original picture) and edge smoothing, window size, display, full screen, V-sync, variable refresh rate, low input lag, 2D filtering, distance blur, outline, aspect ratio and **60 fps battles**. Settings the port cannot change yet are shown greyed out.

**2b. "Settings" in the game's own pause menus.** Every pause menu (versus, story, training...) gets one more line, "Settings", and the pages under it (Video, Audio, Advanced settings) are drawn by the game itself with its font, frame, cursor and sounds. Left/Right (or Cross) change the chosen row's value; "Advanced settings" opens the full settings menu. (`runtime/probe/pause_settings.cpp`: the pause menus are static row tables in the game's data; the port adds a row and builds its pages as menu structures in free memory, and wraps the game's text lookup so the rows show the port's texts.)

**3. Quick saving (autosave).** When the game asks "Save game data?" (and the overwrite question), the port answers Yes by itself, keeps the last picture on screen so no dialog shows, and draws a small saving icon at the bottom right. Off by default; setting "Quick saving" in Misc.

**4. 60 fps battles that adapt.** If the graphics card cannot draw every frame twice, or its video memory runs low, the internal resolution steps down by itself until it can, and comes back afterwards.

**5. Beam struggles by buttons** accept any face button, with a "Struggle strength" setting.

**6. A debug log** (Tech > Debug log, written to `user/debug/<date>`): per-second frame statistics, video memory, slow seconds, where the game spends its time, the settings changed and the autosave's steps. Attach a folder when reporting a problem.

**7. HD textures with the DX disc.** The HD pack is made for the retail disc. With the DX disc the pack is used for everything except the fighters' bodies (`Characters/Body`), which the DX disc changes.

**8. Mods.** A folder in `data/mods` whose files sit at their path on the game's disc replaces those files of the disc (Settings >
Mods, from the next start); the disc image is not changed. `tools/mods/compare_discs.py` turns a modified disc into such a folder: the DX
V1.04 disc's data on the retail disc gives exactly the DX disc's game (its code changes cannot apply: the code is the retail disc's).

## Quick use (no compiling)

1. Download the latest zip from the [Releases page](https://github.com/DannyGT97/Dragon-Ball-Budokai-Tenkaichi-2-Recomp/releases) and unzip it.
2. Put your own `Dragon Ball Z Budokai Tenkaichi 2 DX V1.04.iso` in its `data` folder.
3. Start `bt2-launcher.exe` and choose Play.

`tools/dx/patch-dx.ps1` applies the same hash patch to the original release if you prefer.

## Building

Follow the original's build guide (`docs/guides/BUILDING.md`), then run `python tools/dx/build.py`: it builds the three programs in Release and copies them next to the `data` folder. It refuses to copy while the game is running.

## The disc

Required image: **Dragon Ball Z Budokai Tenkaichi 2 DX V1.04** (`Dragon Ball Z Budokai Tenkaichi 2 DX V1.04.iso`, 3363110912 bytes).
It is **not included** and not distributed here. Find it yourself, and put it in the `data` folder. The `.iso` and `data/` are git-ignored.

The community patcher [Bomber D'fiX](https://github.com/ViveTheModder/bomber-dfix) (v3.8) works on this disc: none of its changes touch `SLUS_214.41`, so the patched disc is still accepted. Keep a copy of the original before patching.

## HD textures (optional)

Not included. The supported pack is [Sal9im's AI-upscaled pack](https://gbatemp.net/threads/dragon-ball-z-tenkaichi-budokai-2-slus-21441-ai-upscaled-texture-pack.658938/) (about 8.3 GB, made for the retail USA game). Unzip it into its own folder inside `data/textures`, so that it ends up as `data/textures/<pack name>/replacements/...`, then switch on "HD textures" in the settings. The textures cost little speed; the main load is the internal resolution, so 2x is the usual choice (4x needs a very powerful card).

## Limitations

The game code is recompiled from the retail executable. Any code changes the DX mod makes inside `SLUS_214.41` are not reflected (data-file changes load normally). Not fully tested; report problems with `user/last-run.log` and the debug log folder.

## Tools for working on the game

- `python tools/dx/build.py` builds and copies the programs. With the game running, the new ones wait in `next` (double-click `next/update.bat` once the game is closed).
- `python tools/dx/lab.py --lab <lab folder> ...` runs the game's probe on a scripted scenario (a fight, a story episode) with scripted pad input and brings back pictures (PNG) of the game's screens at chosen moments, main-RAM dumps and the list of functions the game calls for the first time. A change can be checked without playing. See the file's header for the options.
- `python tools/ghidra/decompile_all.py` writes the whole game's code as readable C (`work/ghidra/decompiled-bt2.c`, about a minute) from the Ghidra project the analysis made, for searching strings, constants and calls.
