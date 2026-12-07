# Resume handoff

Updated: 2026-12-06. Finished work: [December history](2026-12.md).

## State

**ORDER OF WORK (the user, 2026-12-06, supersedes the "PRIORITY" and "NEXT PLAN" lists below; their details stay valid):**
The DX mod is built by `tools/mods/build_dx_mod.py` from `data/mods/DX` and `data/mods/DX-Mod` (local, never in git). Nothing replaces a
character, costume or technique: everything the DX adds comes as extras. Costumes: at most 6 per fighter. Merging the discs is dropped.
1. **The adventure with the whole DX as extras** ([ADVENTURE_PLAN](../plans/mods/ADVENTURE_PLAN.md)). Renumber the DX's fighters to the port's:
   127 to 134, 128 to 135, 107 to 136, 108 to 137, 121 to 138, 109 to 139, 98 stays. A table of the DX's costumes to the port's. The faces
   (`FCE_*.pak`, `ZS2US_1.AFS` entries 2148 to 2438, reordered by the DX). Verify each part headless against the DX disc (`story_sweep.py`: rule,
   rewards, cleared or lost). **The Story of Trunks first** (parts 0 and 2 included; part 2 also stops on the DX disc itself).
2. **Evolution Z and Custom for the added fighters, and the battle portrait** ([EVOLUTION_Z_PLAN](../plans/mods/EVOLUTION_Z_PLAN.md)). Still
   missing: the controlled save test (change one fighter's item or skill in a copy of the save and diff it), which of `0x2C`/`0x2D` is which screen.
3. **A group of up to 250 fighter numbers with a registry** (past the game's 140; see the number limits in [ADDING_FIGHTERS](../guides/ADDING_FIGHTERS.md)).
4. **The three Goku fixes**: Kid Goku's added costumes (Gekiretsu Madan and the ultimate's cameras, the tail's animation), GT Goku's
   transformation (pack names 75; unlock, target costume, ki cost; look for his SSJ and SSJ3 in the DX), Goku (Mid)'s missing audio at his Super
   Saiyan (138's voice pack and lines, the transformation's sound entry). Details in the list below.
5. **A study of BT4's characters in a separate BT4-Mod** (ISO `D:\Roms\PS2\DBZ BT4\SLUS_219.78.DBZBT4B14REV2ENG.iso`). **2026-12-07: the disc is BT3's engine; its file index is decoded (`tools/mods/bt4_index.py`, tables in `BIN/DBZ4.BIN`: u16 sector counts); **The mod exists (`data/mods/BT4-Goku`, built by `tools/mods/build_bt4_goku_mod.py`; fighters 134 to 139, not with the DX mod): waiting for the user's try (select slot, name, transformations, costumes).** Goku (End) is BT4 character 3 (forms 4, 5, 6, 59, 122), to appear in BT2's selector as **Goku (Súper)** (the user's name); BT4's model body is BT2's format: with BT2's header bytes it renders on BT2's Goku skeleton in a fight (`tools/mods/bt4_costume.py`); the texture pak needs a converter (BT2 keeps setup rows BT4 lacks) ([BT4_STUDY](../plans/mods/BT4_STUDY.md)).**
**Done so far on step 1 (2026-12-07):** `add_adventure.py --entries` takes the DX's face region whole; Trunks part 0 bisected headless: the faces are not
the stop, scene B's Future Gohan cutscene pack (134, costume 2) is, and a second failure follows at flip 652; details and next checks in
[ADVENTURE_PLAN](../plans/mods/ADVENTURE_PLAN.md) ("Part 0 bisected"). Steps 2 to 5 not started. The repository moved to its own history
(`DannyGT97/Dragon-Ball-Budokai-Tenkaichi-2-Recomp`, release v0.1.0); the earlier history stays local in the branch `old-history`.
**From the user's try of 2026-12-07 (last to fix):** GT Goku (base, 98) still does not transform in a fight. Goku (Mid)'s audio at his transformation is now right (nothing changed
by us: closed). Kid Gohan's added costumes 4 and 5 have their cameras right; **costume 6 does not**: only at the start of the camera, before the technique runs, in both the
Gekiretsu Madan and the ultimate (the picture shows the sky with the HUD and the technique's name, no fighters). The user's goal: finish every phase and leave the DX mod all working.
**Findings of 2026-12-07 on those two (nothing built or tried yet):** *GT Goku (98)*: his pack names 75 (byte `4b`) and the mod's record for 98 names it (byte 12), but
`reserve_slots.cpp` unlocked only fighters from 134 up in the in-RAM save, and 98's save record is 97's (shared): a source record that was never unlocked is the hypothesis, so
98 is now unlocked too (a source edit, **not built**: the user's game was open, so no exe was replaced; build Release when it is closed, delete `build/probe/Release/bt2-entry-probe.ilk`
first, then ask the user to try). The DX also gives 75 a form back to 98 (record 75 byte 12 = `62`), which the mod does not copy (75 is the original's). *Kid Gohan (4) costume 6*: the mod's
packs 4 and 5 differ from 6 only in the model and texture parts (part 2: 302,208 / 337,744 / 400,416 bytes; parts 3 and 4: 153,600 / 142,528 / 138,816); the model's header floats, the
skeleton and part 17 are the same, so the cause is not found by comparing files: find it by running the technique's start in a fight (`BT2_START_BATTLE` with the costume, the pad script
for the Gekiretsu Madan) and reading what the camera aims at.
**Where things run (the user, 2026-12-07):** everything is done in this checkout (`D:/Proyectos/Recomps/BT2-DX-Recomp`), which is also where the user plays: after a build, copy
`bt2-game.exe`, `bt2-launcher.exe` and `bt2-entry-probe.exe` from `build/probe/Release` to the root of this folder (the previous ones as `*.exe.old`, ignored by git), never while one of
them runs (check with `tasklist`; close nothing unless the user says so). An older copy of the project on the Desktop is not used any more; the exes in this root were stale until 2026-12-07.
`build/probe` here had been copied from that old copy and stayed bound to its sources (a build said "no work to do" for any edit made here); it was reconfigured on 2026-12-07 with
`-G "Ninja Multi-Config" -DBT2_GPU_GS=ON -DBT2_BUILD_GENERATED_PROBE=ON -DBT2_BUILD_KERNEL_PAYLOAD=ON -DBT2_BUILD_STARTUP_KERNEL_PAYLOAD=ON` (a full Release build took 9 minutes at low
priority, 6 jobs). **Known: after the game is closed (or crashes) its launcher and `bt2-entry-probe.exe` processes sometimes stay alive, locking the exes** (seen 2026-12-07 after the Yamcha
crash below; the user asked to end them): check `tasklist` before a build or a copy.
**The Yamcha crash (the user's session of 2026-12-07):** fighter 10, costume 5, pause menu 5 opened, then `Unsupported unaligned word read at 0x00000005` (last guest branch
0x261C34 to 0x28BB60). Not reproduced in a CPU fight (versus pause menu 0, headless or off-screen window): needs the mode (Practice?), what was chosen in the pause menu, and whether
other added costumes do the same. GT Goku's save record (98) is unlocked in the built exes of 2026-12-07 12:22: waiting for the user's try.
**Step 1 (adventure), 2026-12-07:** the DX's adventure is in `data/mods/DX-Mod` (built by `tools/mods/build_dx_mod.py`; the cause of the old crashes and the method are in
[ADVENTURE_PLAN](../plans/mods/ADVENTURE_PLAN.md)): 185 of 200 parts run headless, 12 stop as on the DX disc itself, 3 fail only with the mod (episode 6 part 4, episode 9 part 2, episode 19 part 2). Waiting for the
user's look in play (faces, costumes, texts, the three parts). Next: those three parts; Trunks part 2 and the ten `0x0109D261` parts (a port limit also on the DX disc); then steps 2 to 5.
**The idea behind it (the user, 2026-12-06):** use the DX mod, but a DX character that replaces an original one goes into a free slot
of ours, so nothing is ever replaced. That needs a correct mapping: the DX's replacing characters are specific numbers and do not match
the free slots we add (the table above is that mapping for fighters; every script, record and costume table naming a DX number must go
through it). Costumes: 6 per character for now. Every free slot (fighter and costume) is unlocked in code and unreachable in the game
until something fills it: slots appear in the game as fighters and costumes are added to the mod.
**Decisions of 2026-12-07 (the user):**
- **The group of fighter numbers goes to 250 now** (more later only if needed). The DX characters that replace others in the DX are all placed in free numbers of ours.
- **The bomber-dfix fixes apply too** ([ViveTheModder/bomber-dfix](https://github.com/ViveTheModder/bomber-dfix), GPL-3.0: adapt the behavior, never copy
  its code; the README gives no offsets or file names, only the list, so each fix is found in the DX data and redone here). Its 16 fixes (v3.8): Raditz's
  Great Ape removed from his skills; Z-Item names too long (Son of Paragus, Breakthrough the limit); Goku (End) and Goten swapped in the roster so
  the fusions in Evolution Z show the right faces; Master Roshi, Yajirobe, Mecha Frieza, Cooler, Meta-Cooler and Android 13 moved off the Random/Password slots;
  "Half-Saiyan Energy" Z-Item name; "Vegeta (End)" name in Ultimate Battle Z and Dragon Tournament; Piccolo's 2nd costume instead of the 6th
  (damaged); GT Goku's base Dragon Fist hitting giants; Wild Sense costing 2 Blast Stocks (not 3) for Goku (End) SSJ, Ultimate Gohan, Gogeta (GT) SSJ4 and
  Omega Shenron; Android 18's Super Unyielding Spirit 2; missing interaction voice lines restored (Krillin, Perfect Cell, Syn/Omega Shenron, Bojack against
  Vegeta (Early), Future Trunks, GT Goku, Tien, Yamcha); Nappa's line against Future Gohan off; Lord Slug's Blast 2 sounds; `DBZP.BIN` no longer changing the
  characters of the 3 demo fights; subtitles of Future Trunks against Tien; Goten's and Gohan's portraits in Broly's Second Coming ending. **Each fix goes where
  the character now lives**: a fix on a DX number is applied to the free slot that character got (the registry), and the roster ones (swaps, moves off the
  Random/Password slots) only where they still mean something with our roster. Decide fix by fix when it is reached; the roster ones with the roster work.
- **Design for reordering the roster.** Build the roster from one ordered list (the registry), not from positions written in several places, so moving a
  fighter is a change of that list. It may also reorder the originals, keeping their positions where possible. It is purely visual and applies to every character selector (Dueling,
  Practice and Evolution Z are only the ones thought of so far). The fighter numbers, saves and data never move; only the slot order the screens show.
- **Exes and the lab:** the exes are built in this checkout (`build\probe\Release`), replacing the previous ones; that is where the user takes them from.
  `D:\Proyectos\Recomps\bt2-lab` (own `data`, `saves`, `user`, `assets`, exes of 2026-12-05) was made by an earlier session; the user does not know whether it is
  still used, so do not rely on it: tests run from this checkout. **Before a build that replaces the exes, check the game is not open (look, never close it:
  the user could lose progress); if it is open, wait or ask.**
**Working rules (the user):** tests with no visible window (headless or off-screen), never send keys to windows; one build or run at a time, at
low priority (the user plays on this PC); never close the user's processes; local files (`data/`, `work/`, `user/`, `saves/`, exes in the
root) stay out of git.

**PRIORITY (the user, 2026-12-06, from his try of the DX mod; now item 4 of the order above, after the adventure, Evolution Z and the group of numbers):**
1. **Kid Goku (the DX's added costumes 4, 5, 6, as he counted them): the Gekiretsu Madan (the rush of blasts) and the ultimate look bugged**: they run, but the cameras look wrong. Check whether it happens with the other added costumes too (those are the original's first costume pack with the DX's model parts 0 to 11: a camera or move that belongs to the DX's model part, or to a costume-specific part of the pack such as 32, may differ). The costume with the tail: the tail has no animation standing still or when hit, only when charging ki (minor).
2. **GT Goku (base, fighter 98) still cannot transform** (his pack names 75 as target; check the unlock of 75 in the save, the target's costume, and the ki cost bytes; also look in the DX for his Super Saiyan and Super Saiyan 3 forms: if they are there, add them as fighters/forms too).
3. **Goku (Mid) has no audio when he turns Super Saiyan** (the second form, 138: its voice pack / voice lines or the transformation's sound entry: check the voice character number of 138, `Wii_9`'s voice pack and lines, and the transformation's sound in his `anm`/`eff`).
**ADVENTURE, DECISION (the user, 2026-12-06): later, tokens are short.** The plan proposed for then, the fast one: take all 760 DX battle scripts (`tools/mods/add_adventure.py`, fighter files renumbered) and the DX's whole face region (`FCE_*.pak`, `ZS2US_1.AFS` entries 2148 to 2438: the DX reordered it, so its scripts' face values only hold with its layout), then check every part headless against the DX disc (`story_sweep.py`: rule, rewards, cleared or lost) instead of porting saga by saga. Risks to check: the game's own use of the faces outside the scenes (the gate), the DX's dialogue texts, part 2 of Trunks failing on the DX disc itself. Fallback: only Trunks, its faces translated one by one.

**ADVENTURE, STATE:** The Story of Trunks part 1's battle already runs with Future Gohan from the DX's scripts (`tools/mods/add_adventure.py`, [ADVENTURE_PLAN](../plans/mods/ADVENTURE_PLAN.md)); the faces (`FCE_*.pak` indexes, the DX reordered them) and part 0 and 2 are what stops putting it in the mod.

**NEXT PLAN (the user, 2026-12-06): the adventure mode, with the DX's character and stage replacements, for the story's coherence.**
- List every change the DX makes in the adventure (the battle scripts `GSC_*.gsc`, 670 of 760 differ; format not decoded: [DX_MOD_PLAN](../plans/mods/DX_MOD_PLAN.md) step 2) and apply them to the original game. Start with **The Story of Trunks**: the DX replaces the adult Gohan by **Future Gohan** (fighters 134/135 in the mod: the scripts' opponent numbers must be renumbered from the DX's 127/128) and gives Trunks the matching skin (his costume of that saga). The replacements are meant to follow the plot's coherence (who fights, which stage, which costume).
- **Goku's versions, to settle (how the DX does it):** the roster's Goku slot (retail and DX alike: slot 0, forms 0, 1, 2, 3 = Goku (End) base, Super Saiyan 1 to 3, then the fusions 65, 66, 68) now sits beside the mod's Goku (Early) (136) and Goku (Mid) (137/138): is the slot "(End)" the default? What does the DX call and place each? Also **Goku (R) has a Super Saiyan 4 and so does GT Goku (75, "Goku (GT)" in the DX, the right one)**: find how the DX resolves it (the DX roster, its form lists and the transformation targets in each pack's part 17, records bytes 12 to 15) and mirror it, without replacing anyone.

**Analysis checkpoint (2026-12-06):** the first GSCF inventory is reproducible with `tools/mods/diff_adventure.py`; it finds 670/760 changed entries. See [ADVENTURE_PLAN.md](../plans/mods/ADVENTURE_PLAN.md) for the Trunks entry/value-index table and limits. The GSAC opcode 13001 starts most story battles without arguments; the battle-record opcode 1010 is present in only four retail entries. Next: follow the command registration/consumer and battle setup from 13001 to its external data, then verify the decoded fields in a headless copy. No mod/runtime change was made. `python tools/mods/test_mod_tools.py` passes (6 tests).

Also open: the two costumes that stop the port (Raditz's 5th, Android 18's 6th), GT Goku's rush attack (helper fighters 130 to 133 added, not confirmed by the user).

No pass is open. Last done (2026-12-06): **the one DX mod** (`data/mods/DX-Mod`, `tools/mods/build_dx_mod.py`): the DX's characters that replaced others as new fighters (Goku Early/Mid, Fasha, GT Goku besides Future Gohan), its extra costumes added to the original's, Raditz and Nappa as the DX has them; logs of each fight's fighters and costumes. Waiting: the user's try (costumes, new fighters), and the bottom-edge picture glitch they saw (not reproduced without a window: `BT2_PRESENT_SNAPSHOT` now saves the window's own picture to look at it). Also: Settings > Cheats > Unlock everything / Restore my save (needs `data/complete-save`, local). Next: fix the two costumes that stop the port (Raditz's 5th, Android 18's 6th), Evolution Z and Custom lists, the battle portrait, the adventure's stages (DX_MOD_PLAN steps 2 and 3), the two costumes that stop the port.

Before it: **mods** (folders in `data/mods` that replace the disc's files, Settings > Mods; the DX mod on the retail disc gives the DX disc's pictures exactly) ([mods plan](../plans/mods/MODS_PLAN.md)). Waiting: the user's try of the Mods tab.

Before it: **the user's 20:59 session**: a failed step up goes back to the step that held (no fall to 1x), the log's per-second figures off the game's thread, the disc image kept open and cached, the pause scene checked against the screen, the autosave's cover shorter ([December history](2026-12.md)).

Before it: **resolution changes without the stall or the lost device** (GS memory sized for 16x; single-sampled images kept at a change: 20 to 150 ms instead of seconds), **the debug log written off the game's thread**, **stutters with the game thread's places** (`tools/perf/name_stutters.py`), **the live menu drawn only on change** (the settings' lag) ([December history](2026-12.md)).

Before it: **the display's drop after each menu fixed** (the presenter held pictures ~55 ms for 10 s; the automatic resolution then fell to 1x), **a debug log of what the display gets** (`display.log`, new `summary.csv` columns), and **the menu with the game going on in its pause** (music plays on; Escape in a fight pauses the game by Start first) ([December history](2026-12.md)).

Before it: **the in-game menu over the game's own picture** (composed on the GPU, so the edge filter shows behind it), **previews in the drop-down lists** (Cross keeps, Triangle undoes), the lists lighter, and **the scene without the game's pause box** behind the settings opened from the pause ([launcher plan](../plans/launcher/LAUNCHER_PLAN.md), its section of this date).

Before it (2026-12-05, evening): **Effects: an edge filter and a sharp stage blur; the display kept awake; the
menu's backdrop in the game's shape.** "Edge filter" (Off, Light, Strong: `shaders/edge_smooth.comp` in the window presenter, on the
renderer's pictures before scaling), "Sharp stage blur" (`parallel_gs_linear_blur.patch`), "Distance blur" moved to Effects; dithering
off was dropped (BT2 never sets DTHE); the other locked effects need their passes found in GIF dumps ([image quality plan](../plans/graphics/IMAGE_QUALITY_PLAN.md)
steps 7 to 8). The black screen at 15:55 was Windows' screen-off timer (a gamepad is no input to it): the game program keeps the display
awake while the game runs. The in-game menu draws the game behind it where the window shows it (16:9 in widescreen). The Vulkan SDK
(`glslc`) is installed on this PC (`C:/VulkanSDK/1.4.363.0`). Noticed, not looked into: the user's session of 15:27 left
`user/auto-resolution` with 60 at 1x "no step up" (`16 1 1 1`, a fall at 112 s after a change of target) ([December history](2026-12.md)).

Before it (2026-12-05): **the frame rate target (30/60/90/120) applies at once, without the drops the user saw**: the
internal resolution falls only when the card is the limit, quicker, back up when at ease, remembered per target; the other pictures of a
frame at 90 and 120 are left out when late and fewer per frame when often late (`gs/gpu/pictures_per_frame.h`) ([December history](2026-12.md)).
Then **the in-game menu opens straight into the settings** (the ways out in a last tab, "Exit"; Back resumes), over the whole screen
with the game paused, in the game's pause-box blue with a rounded white edge; **the resolution per target remembered between sessions**
(`user/auto-resolution`), so the first fight starts at it; a fall goes straight to the samples that fit (the card's work per picture
measured), a step up that did not hold is not retried, and a Vulkan pipeline cache (`user/pipeline-cache.bin`) ends most compile stalls;
120 holds (the pictures per step lowered only when a quarter of frames leave one out, no step up while fewer are drawn, no judging across
a pause). Open: two 220 ms flips once at 120 in the lab, not repeated. Waiting for the user's try in play (fights and the open world, changing the target while playing; the menu).
Gate in this checkout (DX disc only, no PCSX2 captures): the battle run against its DX baseline, the comparisons skipped with the
reason, `native-services` updated; `python: audio` passes since `scipy` was installed (the user's word, 2026-12-05); the retail disc image is `data/DragonBall Z - Budokai Tenkaichi 2.iso`: the gate with it passes, the battle run on the retail baseline exactly (2026-12-05); the comparisons with PCSX2 still need their captures (`work/pcsx2-capture`, from the original repository or new PCSX2 sessions) ([December history](2026-12.md)).

Before it (2026-11-28): **the game starts without a sound device** ([issue 5](https://github.com/oric212/BT2-Recomp/issues/5): with no playback device the run goes on in silence and logs "Sound off"; the HD textures named in the report were not the cause) ([November history](2026-11.md)). Gate: passed (31/31, battle hash `aeff76be1011da3b`).

Before it (2026-11-17): **the guides rewritten for readers** (the player's guide, online, building) and a new **saves guide** (`docs/guides/release/SAVES.md`, packaged as `SAVES.txt` from the next release) ([November history](2026-11.md)). Gate: passed (31/31, battle hash `aeff76be1011da3b`).

Before it (2026-11-16, night): **voices at the original's level** (the CRI streams mixed as the original's driver does: each player's volume and pans; speech had been about 5 dB too quiet) with a **Voices** volume of their own ([sound plan](../plans/sound/SOUND_OUTPUT_PLAN.md), "Stream mixing"); the **PCSX2 comparison closed** at the user's decision ([plan](../plans/validation/PCSX2_COMPARISON_PLAN.md)); **grades by evidence** in PROG.md, the README and the status map; **release v0.2** ([notes](../guides/release/RELEASE_NOTES_v0.2.md)). Gate: passed (31/31, battle hash `aeff76be1011da3b`).

Before it (2026-11-16, late night): **the Dueling screen and character selection equal PCSX2's** (sessions `menus8`, `menus9`: 21 calls; routes in `config/pcsx2_pad_character_select.txt`). Before it: **overlay sites for PCSX2 sessions** (an installer stub writes them after the overlay's load) and **the main menu's two steps equal PCSX2's** (session `menus7`, six calls). Before it: **PCSX2 sessions play a pad script** (`session.py --pad-script`, presses in the raw controller block) and reach the main menu with the card's save (`config/pcsx2_pad_main_menu.txt`); step 4 continues with sites in overlay code ([plan](../plans/validation/PCSX2_COMPARISON_PLAN.md), "Step 4, input for other screens"). Before it: **the film decoder takes PCSX2's arithmetic** (the user's decision): the integer IDCT and PCSX2's inverse quantisation rounding in `runtime/ee/ipu_block.cpp`; the opening film's decoded data now equals PCSX2's byte for byte, the last unexplained difference at a fight's first frame gone ([plan](../plans/validation/PCSX2_COMPARISON_PLAN.md), "The film decoder's rounding"). Before it the same evening: the **PCSX2 comparison's globals**: the port now runs PCSX2's own route to the fight (`BT2_EE_CALL_SET`, the session's `--set`; the session's card), and every remaining difference at the fight's first frame has a writer and a cause but one: picture data one step apart, most likely the IPU's inverse DCT rounding ([plan](../plans/validation/PCSX2_COMPARISON_PLAN.md), "Step 5, the route run"). Before it the same day: **controller support** at the user's request: the DualShock 4 (USB, Bluetooth, Sony's adapter) and generic HID gamepads (8BitDo in D-input or Switch mode, plain USB pads; buttons by a layout per maker), several HID pads at once (`runtime/host/hid_gamepads.h`, `playstation_report.h`, `generic_gamepad.h`); XInput and the DualSense's reading unchanged, nothing counted twice (XInput's HID interfaces, Microsoft's Bluetooth pads, keyboards declaring a gamepad left out). Then the **PCSX2 comparison's controller ports explained**: the per-field motor update's counted bytes equal in every poll; the other words stack leftovers; the reply never read; PCSX2 drops 6.5% of the motor commands while DBCMAN is busy, without an EE difference ([November history](2026-11.md)). Gate: passed (31/31, battle hash `aeff76be1011da3b`).

Before it (2026-11-13, night): the [PCSX2 comparison](../plans/validation/PCSX2_COMPARISON_PLAN.md)'s step 8: the service log's records carry their buffers' first 24 words (both sides); three faults in the port's native replies fixed (LOADFILE's module IDs from 0x19, CRI's handles at the original's work-area base 0xB7F30, FILEIO's descriptors the lowest free from 2; SOUNDS's status words 8 and 13 follow the IOP's layout, which differs with the cards' state: taking PCSX2's values failed the gate's comparison without cards, so they stay the port's); from boot to the title demo every service equals PCSX2's but for the disc reads' chunks (timing), registers and IOP bytes the game does not read (explained in the plan), and the controller ports' asynchronous replies (open). Session `rpc4` and the port's log `work/rpc/port-rpc6.txt` are the current pair. Then **release v0.1 published** at the user's word (GitHub release `v0.1`, tag on the release commit): the player's guide `docs/guides/release/README.md` with known issues (the user's wording: story mode "partly tested"; Frieza over the ocean left out), release notes `docs/guides/release/RELEASE_NOTES_v0.1.md`, the package `dist/BT2-Recomp-v0.1.zip`; smoke-tested from a folder outside the repository (the disc hard-linked into its `data`, 30 s without an error). The test folder `D:/bt2-pkgtest` is left for the user to delete (a safety check stopped its removal; deleting it removes only the disc image's hard link). Gate: passed (31/31, battle hash `aeff76be1011da3b`); one earlier gate run had a unit test fail inside CTest at 20 parallel jobs (which test is not known: the gate keeps only the summary), not reproduced in 11 runs at 6 and 20 jobs nor in the next gate.

Before it (2026-11-13, evening): step 8 started (`session.py --rpc-log`, `BT2_RPC_LOG`, `rpc_compare.py`); the port's bilinear rounding measured. Before it: step 7 at fight frames with the fighters and effects (900 to 3000, sessions `gs4` and `gs5b`): textures, uploads and depth equal, pictures within the renderers' rounding, the port slightly brighter where additive layers stack; PCSX2's software renderer now on one thread in sessions (its threads drew the radar half done). Before it (2026-11-13): the setting Quick start ([launcher plan](../plans/launcher/LAUNCHER_PLAN.md), "Quick start"; in the gate). Before it (2026-11-12, late): the user's reports after an online match ([November history](2026-11.md)): the game no longer sticks when the other player leaves (exit code 4, the reason on the launcher's online page); the HD lit-variant limit 48 to 64 (fighters' faces popping); the native pass `underwater` (Namek's under-water picture from the frame's samples). The recovery prompt online: no port fault found, waiting for the user's details.

Before that, the same day: Last done (2026-11-12): the [PCSX2 comparison](../plans/validation/PCSX2_COMPARISON_PLAN.md), steps 1 to 3: sessions with resumable checkpoints (`tools/pcsx2_compare/`); three code faults fixed (SQRT.S's register and rounding, MOVN/MOVZ's width); the fight frame's logic and draw steps, a full versus battle and 300 consecutive frames (session `trajectory`, every replayable call of the fight loop) equal to PCSX2; checkpoints stored as changed pages; the replay loads VU0's R register where the runtime keeps it.

**Release package:** `dist/BT2-Recomp-v0.2.zip` (2026-11-17, published as GitHub release `v0.2` at the user's word, tag on `d0d7c8e`; smoke-tested from `D:/bt2-pkgtest/v0.2` with v0.1's settings, 40 s without an error). `v0.1` from 2026-11-13. The folder `D:/bt2-pkgtest` is left for the user to delete (it holds only hard links to the disc image).

Also done (the same day): step 9's first part, the game's own input delay: logging sites that do not wait (`session.py --log`, `--set`), `BT2_EE_CALL_SUMS` for the port, `input_delay.py`; a press at fight frame 480 changes the lists in its frame and VU1 a frame later in both programs (sessions `delay-base`, `delay-x480`, `delay-u480`; port runs in `work/latency/`).

Then step 9's second part: `press_to_screen.py` (unpauses timed from `SendInput` to the first changed picture, windowed): port 104 ms median with Low input lag, 111 ms at 60 fps, 133 ms without; PCSX2 108 ms (`work/latency/*.json`).

Then step 5, loaded data, at a fight's first frame: `BT2_EE_CALL_RAM` (the port's RAM before a call) and `loaded_data.py` (ranges against `config/pcsx2_compare_regions.json`); sessions `loaded` (the versus battle, the comparison that counts) and `loaded-demo` (the plain title demo: another draw, not comparable). The loaded fighters and stage equal; 23 KB of globals differ by route, not yet explained one by one; sticks at rest `0x80` in the port against PCSX2's `0x7F`, the fight the same with either (lists and VU1 in 1,427 frames).

Then step 6, VU1: the kick `0x28B090` replayed through the port's VIF1 and VU1 with VIF1's registers (`hardware.bin`, read by the stub) and VU1's (`vu1-regs.bin`, found in PCSX2's `VURegs` by `vu_registers.py`); sessions `vif1d` (microVU) and `vif1f` (`--vu1-interpreter`), compared at `@102EE0` (the chain finished). The I-bit fault fixed (interpreter, translator, hand-written clipper; `vu1_native.cpp` regenerated from `work/perf/vu1-census`); VU1's data memory equal after all five chains; battle baseline rerecorded. Sessions `vif1`, `vif1b`, `vif1c`, `vif1e` were steps on the way (no hardware or VU1 registers, or snapshots before the chain ended).

Then step 7 started: save states through PINE at checkpoints (`--save-state`), `gs_memory.py` (GS.bin version 9, GS memory at 425), the replay's GIF setup and GS memory out, `gs_compare.py`; session `gs3` (fight frame 300: kick `@102ED8`, settled at the frame's end `@102F08`). Textures exact, Z 1 word, the frame within ±1 to 2 levels but 1,047 pixels.

The pass was ended by the user while a session for fight frames 900 and 1500 (`gs4`) was running; it was stopped and its partial output deleted. [VALIDATION.md](VALIDATION.md) was rewritten by topic, the PCSX2 comparison first (the user found it unreadable).

**Next:** the [implementation plan](../project/IMPLEMENTATION_PLAN.md)'s order: the user's open reports, then picture and responsiveness. The PCSX2 comparison is closed (optional: the story map's and a town's logic, the fight comparisons in the gate).

## Waiting for the user

- **The menu with the music (2026-12-05, late night):** the open world's pause behind the settings, the music playing on, Escape in a fight; the display after closing the menu; the new `display.log` in their next debug log.
- **In-game menu over the game (2026-12-05, night):** the scene without the pause box behind the settings opened from the game's pause, the lists' preview (Cross keeps, Triangle undoes), the lighter lists, the edge filter seen behind the menu.
- **Effects (2026-12-05, evening):** the edge filter at Light and Strong at 1x and 2x in play, the sharp stage blur over other stages; the menu's backdrop in widescreen; whether the screen stays on through a long fight.
- **In-game menu (2026-12-05):** the settings at once, the Exit tab, the pause-box blue.
- **Frame rate target (2026-12-05):** their try at their settings (16x, HD): a change of target while fighting and in the open world should apply at once (one short stall when the resolution changes); no drops of a second at 90 and 120; which resolution each target settles at.
- **Controllers (2026-11-16):** a DualShock 4 (USB and Bluetooth) and an 8BitDo in D-input mode tried in play: the buttons where expected (face buttons by position: bottom is Cross), the sticks and d-pad; the DualSense and Xbox pads as before; two pads for 1P vs 2P.
- **Release v0.2 (2026-11-16):** players' reports; whether the fights' shouts (not checked: effects or streams) sit right against the voices.
- **Quick start (2026-11-13):** their try of the setting (Settings, Game files): the black screen while the logos and film pass, the time to the main menu, their save loaded; on a new card the save created.
- **From the pass after the online match (2026-11-12):** their look at the under-water picture on Namek (`work/frames/underwater/cmp-fix.png`, before and after) and whether characters under water now look HD; fighters' sharpness online; leaving an online battle (the other side's game should end within seconds, the launcher saying why); for "press O to recover": which fighters, attack and side when it was missing.
- **Open reports, documented only:** the destroyed Namek still flickers at 60 fps after the lava fix: what, when, with 60 fps only? ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Still present for the user"); Frieza over the ocean with HD: a doubled outline, broken lines, blocky water, the user suspects the HD streaming ([HD textures plan](../plans/graphics/HD_TEXTURES_PLAN.md), picture in `work/frames/hd-textures/`); characters under water not in HD (same plan); a texture glitch in the first HD fight.
- **In play, with the release package:** online on two PCs (lock-on from "FIGHT!", the connect screen, pausing; guide `docs/guides/release/ONLINE_SETUP.md`); Low input lag (60 fps fights or quicker 30 fps ones); on the RX 9070 XT the HD faces and the fade; Variable refresh rate, beam struggles by buttons, the second controller; distant fighters' sharpness (a PCSX2 picture of the expected look).
- **Their decisions:** responsiveness step 7; a matchmaking server, rollback, publishing.

## How the user runs things

- **Game folders** next to `bt2-game.exe` (`build\probe\Release`): `data` (disc image; the HD pack in its own subfolder of `data\textures`), `saves` (one folder per card), `user\settings`, `user\last-run.log` (names the card in slot 1; the user's own runs on this PC write `D:\Cs\Cpp\BT2-Recomp\user\last-run.log`, which says why 60 fps or a session stopped).
- **Their settings:** fullscreen at window scale 4, 16x, HD, widescreen, 60 fps, light depth of field.

## How to run (automated)

- **Gate:** `python tools/gate/run_gate.py --disc <iso>`.
- **The CPU fight headless:** `BT2_START_BATTLE=0,1,0` with `run_startup_probe.py --config Release --frames 2000 --pad-script ""`; with HD `BT2_HD_TEXTURES=<absolute path of the pack subfolder>`; a story fight `BT2_START_EPISODE=0,0,marker:14`.
- **Saving:** `BT2_CARD_FOLDER=<card folder>`; the title's New Game with Yes to "create a save file" (pad script: the gate's starts, then `2500:cross,2650:left,2700:cross`). Original saves: `tools/saves/card_image.py` reads PCSX2 card images, `import_save.py` `.cbs` files.
- **Online over loopback:** `BT2_NET=host:7411` and `BT2_NET=join:127.0.0.1:7411`, each its own `--report` and `--pad-script` (two runs at once are allowed here).
- **Input delay:** `session.py ... --set %101A60:1:a0=0,a2=0,a3=1 --set %101AB0:1:a2=0 --set %101AF8:1:a3=0 --log "@102EE0:700,word=3B0C2C[,press=480/2/3B0C2C/4000]" --log @102F08:700,word=3B0A84,word=3B0A80,sum=430000-457000,sum=1100C000-11010000,sum=530000-557000 --until @102F08` (about 4 minutes); the port: `BT2_START_BATTLE=8,120,9,23 BT2_START_BATTLE_PLAYER=1 BT2_EE_CALL_SUMS="<file>:102ee8,102ec8:3b0c2c:430000-457000:1100c000-11010000:530000-557000"`, frame 480's read at field 1489; then `input_delay.py`. Presses during the intro (before frame 471) do nothing.
- **PCSX2 comparison sessions:** `tools/pcsx2_compare/session.py` with the PCSX2 copy, BIOS and card copy under `work/pcsx2-capture/ai-think-before-200/` (`package/pcsx2-qt.exe`, `profile/PCSX2/bios/scph39001.bin`, `profile/PCSX2/memcards/Mcd001.ps2`); about 200 s to the demo battle, which `--site %101A60:1:1:1 --edit %101A60:a0=0,a2=0,a3=1` makes a full versus battle; end with `--until <site>`; each checkpoint 32 MB under `work/pcsx2-compare/`; then `compare_calls.py --session <name>` ([TOOLS.md](../guides/TOOLS.md#comparing-with-pcsx2)).
- **VU1 against PCSX2:** `session.py ... --site "@102ED8:300:3:300:after" --site "@102EE0:300:3:300" --until "@102EE0"` (add `--vu1-interpreter` for PCSX2's VU1 interpreter); `compare_calls.py --session <name>` replays each kick and lists VU1's data memory; compare against the `@102EE0` checkpoint when PCSX2's chain may not have ended at "after" (D1_CHCR in `hardware.bin` word 25).
- **The service log:** `session.py ... --site %101A60:1:1:1 --rpc-log 1000000 --until %101A60` (about 200 s); the port: `BT2_CARD_FOLDER=<absolute copy of work/pcsx2-compare/card-pcsx2> BT2_RPC_LOG=<absolute file>` with `run_startup_probe.py --config Release --frames 3000 --pad-script ""`; then `rpc_compare.py --session <name> --port <file>`.
- **A replay's draws:** `BT2_GIF_DUMP=0:2:<absolute file>` in the environment of `gs_compare.py` (or the replay), then `gif_dump_draws.py <file> --registers`.
- **GS memory against PCSX2:** `session.py ... --site "@102ED8:300:1:1" --site "@102F08:300:1:1" --save-state "@102ED8" --save-state "@102F08" --until "@102F08"`, then `gs_compare.py --session <name> --call "@102ED8-300-before" --settled "@102F08-300-before"` (about 1 minute; pictures in `work/frames/pcsx2-compare/`). Compare at the frame's end: PCSX2's GS may still be drawing just after the kick.
- **The port along PCSX2's route:** `BT2_CARD_FOLDER=<absolute copy of work/pcsx2-compare/card-pcsx2>`, `BT2_EE_CALL_SET="%101A60:1:a0=0,a1=23,a2=0,a3=1;%101AB0:1:a2=0;%101AF8:1:a1=72,a2=0,a3=0,t0=0,t1=0,t2=1,t3=1;%101AF8:2:a1=1080,a2=0,t0=0,t1=0,t2=1,t3=1;%24AF50:1:a0=9"`, `BT2_EE_CALL_RAM=<absolute file>:102ef8:1`, `run_startup_probe.py --config Release --frames 14000 "--pad-script="` (the call comes at field 11,199); then `loaded_data.py --pcsx2 work/pcsx2-compare/loaded/step-b-1-before --port <file>`.
- **Loaded data:** the port's RAM with `BT2_EE_CALL_RAM=<absolute file>:102ef8:1` and the starter's battle (`BT2_START_BATTLE=8,120,9,23 BT2_START_BATTLE_PLAYER=1`, field 531); `loaded_data.py --pcsx2 work/pcsx2-compare/loaded/step-b-1-before --port <file>`. In PowerShell an empty pad script is `"--pad-script="`.
- **Pictures:** `BT2_GPU_GS_SNAPSHOT="<flip>:<absolute path>.ppm;…"`; 60 fps: `BT2_SIXTY_FPS_SNAPSHOT`, `BT2_SIXTY_FPS=check`. Other tools: [TOOLS.md](../guides/TOOLS.md).

## Rules learned the hard way

- **Rebuild Release (all) before handing a build over;** a build fails to link while a game window is open.
- **Measure at the user's settings and content;** headless for processor work, the window for what the player sees.
- **60 fps pictures are judged by looking;** the difference score only picks pictures.
- **Every VU1 or VIF1 change keeps the gate's baseline** (`tools/gate/battle_run.py`).
- **The graphics device's lock couples every thread:** change the frame only at the flip, a readback or a picture shown.
- **Paths given to the probe are absolute** (the HD pack, snapshots, cards); the HD pack's path is its subfolder.
- **The Release probe links incrementally:** after editing a `bt2-ee-runtime` source, delete `build/probe/Release/bt2-entry-probe.ilk` before building (a target-only build once kept the old code), and check a new string is in the executable.
- **Shell heredocs corrupt backslashes;** write such files with the file tools.
- **PCSX2 sessions:** the software renderer on one thread (the null one stops at an assertion dialog in a versus battle; with threads it drew a draw's source half done); a stub's data on a page apart from its code (PCSX2 write-protects compiled code); ask only for checkpoints that will come, or end with `--until`.
