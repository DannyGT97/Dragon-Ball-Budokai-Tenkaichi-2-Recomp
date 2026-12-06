# Dragon Ball Z: Budokai Tenkaichi 2 Recomp v0.3

*Dragon Ball Z: Budokai Tenkaichi 2* (PS2) as a native Windows program, by DannyGT97. Based on [BT2-Recomp](https://github.com/oric212/BT2-Recomp) by oric212, whose recompilation, runtime and tools this project builds on.

**You need your own copy of the game.** Nothing of the game is in this download: put your disc image (`.iso`) into the `data` folder. The retail USA disc (SLUS-21441) and the modified **DX V1.04** disc both work.

## New in v0.3

- **Frame rate target: 30, 60, 90 or 120** pictures a second in fights and the open world, changed while playing. The internal resolution adapts by itself to what the graphics card can keep, and remembers it between sessions.
- **A new in-game settings menu** (Escape, Start + Select, or "Settings" in the game's own pause menu), with tabs, over the game's picture. The game stays paused in its own pause while it is open, with its music playing. Drop-down lists try each option as you move over it; Cross keeps it, Triangle goes back.
- **"Settings" in the game's pause menus**, drawn by the game itself, for the most used options.
- **Effects:** an edge filter (Off, Light, Strong) that smooths jagged edges at a low internal resolution; a sharper stage blur; the distance blur's strength.
- **Quick saving:** the game's "Save game data?" questions are answered by themselves, with a small icon instead of the dialogs.
- **Smoother play:** changing the resolution or the frame rate target no longer stalls for seconds; fewer drops at the start of fights; the screen stays on while you play with a gamepad.
- **A debug log** (Settings > Tech) that records what reaches the screen each second and explains any drop, for reporting problems.

## Install and play

1. Unzip into a folder of its own.
2. Put your disc image into `data`.
3. Start `bt2-launcher.exe`, choose your disc under Settings > Misc > Game disc if you have more than one, and press Play.

See `README.txt` for the controls, the HD texture pack and the known problems.
