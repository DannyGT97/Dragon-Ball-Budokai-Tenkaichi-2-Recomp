# Dragon Ball Z: Budokai Tenkaichi 2 Recomp v0.1.0

*Dragon Ball Z: Budokai Tenkaichi 2* (PS2) as a native Windows program, by DannyGT97. Based on [BT2-Recomp](https://github.com/oric212/BT2-Recomp) by oric212, whose recompilation, runtime and tools this project builds on. GPL-3.0.

**You need your own copy of the game.** Nothing of the game is in this download: put your disc image (`.iso`) into the `data` folder. The retail USA disc (SLUS-21441) and the modified **DX V1.04** disc both work.

## What this release is

The first release of this repository. It carries everything of the earlier builds (frame rate target of 30, 60, 90 or 120, the in-game settings menu, effects, quick saving, HD textures, online battles, more controllers, the debug log) and starts the **DX mod as extras**: nothing of the original game is replaced.

## The DX mod as extras

- **Mods** (Settings > Mods): a folder in `data/mods` replaces single files, or single entries of the game's archives, of the disc image without changing it.
- **Reserve slots:** a row of extra slots after the character select screen's, for new fighters. The game keeps ten spare fighter numbers (130 to 139); new fighters are placed there.
- **New fighters from the DX** that replace others in the DX itself, here added as new fighters: Future Gohan (and his Super Saiyan form), Goku (Early), Goku (Mid) (with his Super Saiyan form), Fasha and Goku (GT).
- **The DX's extra costumes** for 51 fighters, added to the original's.
- **Settings > Cheats > Unlock everything / Restore my save**, to try the extras without playing for them.
- The mod itself is not in the download (it is made from your own DX disc): see `README-DX.md` and `docs/guides/ADDING_FIGHTERS.md` in the source.

## Install and play

1. Unzip into a folder of its own.
2. Put your disc image into `data`.
3. Start `bt2-launcher.exe`, choose your disc under Settings > Misc > Game disc if you have more than one, and press Play.

See `README.txt` for the controls, the HD texture pack and the known problems.

## Known problems

- Checked without a window but not yet by players: the new fighters' fights and the added costumes. Two costumes stop the game and are left out (Raditz's 5th, Android 18's 6th).
- Kid Goku's added costumes: the rush of blasts and the ultimate show wrong cameras.
- Goku (GT) cannot transform; Goku (Mid) has no audio when he turns Super Saiyan.
- The added fighters do not show in the Evolution Z and Custom lists, and their battle portrait is another fighter's.
- The adventure mode does not use the DX's replacements yet.
- The open reports of the earlier builds still stand: the destroyed Namek flickers at 60 fps, and with HD textures Frieza over the ocean and characters under water look wrong.
- Story mode has only been partly tested.
