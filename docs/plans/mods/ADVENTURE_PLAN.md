# Análisis de las diferencias de aventura del DX

Estado: análisis inicial, 2026-12-06. Este documento registra únicamente campos numéricos medidos; la herramienta guarda sus resultados detallados en `work/adventure/`, fuera del repositorio.

## Fuentes y método

- Se compararon `DATA/ZS2US_1.AFS` de los discos retail y DX V1.04, leyendo la misma entrada AFS por índice. El conteo reproducido es **670 entradas GSC distintas de 760**.
- Las entradas empiezan con `GSCF`. `tools/ps2recomp/story_scenes.py` ya interpreta las secciones `GSHD`, `GSCD`, los bloques `GSAC` y la tabla `GSDT`. La nueva herramienta `tools/mods/diff_adventure.py` genera el inventario de cambios de tamaño, bytes, palabras GSDT e instrucciones GSAC, sin copiar datos del juego a documentos.
- Ejecución: `python tools/mods/diff_adventure.py <retail.iso> <dx.iso> [--csv work/adventure/diff.csv]`.
- Un índice GSDT no tiene significado por sí mismo: los comandos consultan entradas por índice y los argumentos pueden usar tipos distintos. No se asigna significado de etapa, luchador, traje, forma o diálogo hasta seguir el consumidor del comando y comprobarlo en una partida.

## Primer caso: grupo de Trunks

Los nombres DX agrupan las entradas 216–224 como `GSC_183_Trunks_00A.gsc` a `GSC_191_Trunks_02C.gsc`. La tabla conserva los índices de palabras que cambiaron, no atribuye semántica todavía. `tamaño` y `bytes` son retail → DX; los índices GSDT son cero-basados.

| Entrada | Archivo DX | Tamaño | Bytes distintos | Palabras GSDT distintas |
| ---: | --- | ---: | ---: | --- |
| 216 | GSC_183_Trunks_00A.gsc | 1552 → 1040 | 374 | longitud: 8 → 4 |
| 217 | GSC_184_Trunks_00B.gsc | 1824 → 1824 | 16 | 19, 32, 33, 34, 36, 37, 64, 81, 82 |
| 218 | GSC_185_Trunks_00C.gsc | 2192 → 2192 | 12 | 12, 53, 54, 55, 57, 59, 60, 61 |
| 219 | GSC_186_Trunks_01A.gsc | 1552 → 1552 | 2 | 3 |
| 220 | GSC_187_Trunks_01B.gsc | 2160 → 2176 | 29 | 2, 37, 42, 48, 49, 50, 77–91 |
| 221 | GSC_188_Trunks_01C.gsc | 1600 → 1600 | 15 | 19, 31, 36–42 |
| 222 | GSC_189_Trunks_02A.gsc | 1552 → 1632 | 164 | longitud: 8 → 12; 3 |
| 223 | GSC_190_Trunks_02B.gsc | 1952 → 1968 | 72 | 2, 33, 38, 44–46, 83 |
| 224 | GSC_191_Trunks_02C.gsc | 1248 → 1248 | 4 | 14, 21, 26, 28 |

La primera inspección de bloques confirma que los archivos `00B`, `00C`, `01B`, `01C`, `02B` y `02C` contienen diálogos/escenas (`GSAC`); ninguno tiene un comando GSAC 1010. Los archivos `00A`, `01A` y `02A` contienen el mapa y marcadores. Por ello, **todavía no se puede afirmar qué batalla sustituye al Gohan adulto ni qué bytes fijan el traje de Trunks**. La tabla completa reproducible de índices GSDT y opcodes está en `work/adventure/diff.csv` tras ejecutar la herramienta.

## Renumeración que deberá aplicar el mod

| Personaje DX | Número DX | Número del mod retail |
| --- | ---: | ---: |
| Gohan del Futuro, forma base | 127 | 134 |
| Gohan del Futuro, forma Super Saiyan | 128 | 135 |
| Goku (Early) | 107 | 136 |
| Goku (Mid), base | 108 | 137 |
| Goku (Mid), Super Saiyan | 121 | 138 |
| Fasha | 109 | 139 |
| Goku (GT) | 98 | 98 |

Esta tabla expresa la traducción de números ya adoptada por el mod. No prueba que cada número aparezca en una instrucción concreta de aventura.

## Certeza y cuestiones abiertas

**Medido:** hay 760 entradas GSC y 670 difieren; el grupo de Trunks ocupa las entradas 216–224 del AFS DX; los contenedores GSCF y sus bloques GSAC/GSDT se pueden leer; el barrido guarda índices de valores, opcodes, tamaños y bytes alterados.

**Probable, pendiente de verificar:** algunos de los cambios en entradas Trunks 184–191 corresponden al contenido narrativo DX de esa saga. Hace falta enlazar los comandos que disparan la batalla con sus datos externos y los identificadores de archivos de personaje/escena.

**No decidido:** los campos exactos de etapa, lados, luchadores, trajes, formas, salud y AI; las escenas de apertura/cierre asociadas a cada combate; el mapeo completo de diferencias por saga; qué enfrentamientos del DX cambian de verdad; qué batalla de Trunks pone a Gohan del Futuro y cuál es el campo del traje de Trunks; orden/nombres de las variantes de Goku en el roster y el destino de Super Saiyan 4.

## Siguiente trabajo

1. Seguir desde el arranque de combate de aventura (`0x255EA0`) hasta el origen de los datos que alimentan los setters, y desde allí identificar los consumidores de los comandos vistos en `00B`/`00C`.
2. Leer el mapa/tabla de recursos de aventura y enlazar cada inicio de batalla con su archivo de datos. No inferir el número de entrada GSC a partir de un nombre truncado retail.
3. Decodificar campos, probar una copia de una sola entrada y arrancar la batalla correspondiente sin ventana. Añadir pruebas sintéticas para cada campo decodificado.
4. Completar la comparación por sagas, registrar aparte los simples cambios de número DX y los cambios de trama, y solamente entonces preparar el parche de aventura de Trunks dentro de `data/mods/DX-Mod`.
5. Resolver la tabla del roster DX y las listas `progress_chara_param.dat`/parte 17 para las formas de Goku y SSJ4, conservando todos los personajes originales.

No se modificó el runtime ni el mod. Ningún disco, script de juego, captura o salida generada se añadió al repositorio.

## The Story of Trunks, measured (2026-12-06, second pass)

Episode 8 (parts 0 to 2; scenes A map, B story, C battle: entries 216 to 224). Run headless on the retail disc, on the DX disc and on the retail disc
with the DX's nine scripts: `tools/ps2recomp/story_sweep.py --episodes 8` (pictures in `work/adv/{retail,dx,mod}`).

- **What a script holds** (decoded with `tools/ps2recomp/story_scenes.py`'s parser; `work/adv/dump_scene.py` prints a scene's commands with their
  values): the values (GSDT) are plain words. Command 4001 is `slot, costume pack file, animation script file` of a cutscene character (the files are
  the archive numbers 13234 + `ZS2US_2` index, a fighter's nine files at 44219 + 9 x fighter + k, k 0 to 5 the costume packs, 8 the animation script);
  4005 a face pack of `ZS2US_1.AFS` (`FCE_*.pak`); the battle record's words (rule kind, rewards, the teams) are in the script that starts the battle
  (the B scene of a part), copied to the record at 0x3B26E8 when it runs.
- **The saga's changes are few** (every changed value of the nine scripts was listed): the cutscene Trunks (fighter 33, costume 1) becomes the DX's
  third costume of Kid Trunks (fighters 54 and 55: the Future Trunks look) with Teen Gohan's animation script; the adult Gohan (47, 48) becomes Future
  Gohan (127 and 128 in the DX: his second costume); Fasha's (109) animation script appears in one scene; faces (below); the part 1 battle's team words
  and rewards (rule 0 to 1; items 464 and 557); part 2 uses Trunks's second costume (33.1).
- **Done (`tools/mods/add_adventure.py`)**: takes the saga's scripts from the DX disc and renumbers the fighter files to the port's numbers
  (127 to 134, 128 to 135, ...), and can copy a file the scripts use whole into an unused placeholder file (`--copy 54.2=54.5`). **Part 1's battle
  works on the retail disc with them**: the player's side is Future Gohan (the DX's look, Super Saiyan in the orange gi) against Android 17, as on the DX disc
  (rule 1, rewards 557-464), where the retail disc has the adult Gohan in purple.
- **Not done: the faces.** The scripts load `FCE_*.pak` face packs by `ZS2US_1.AFS` index, and the DX has reordered that whole region (249 of its 291 entries
  differ; `FCE_FUTURE_GOHAN_0_1P` is entry 2208 in the DX, where the retail disc keeps another face): a script's face value must be moved to the retail index of
  the same face, or the face copied to an unused entry. The retail names table is cut at 13 characters (`FCE-ANDROID_1`), so the order of the retail faces has
  to be taken from the game's own lookup. Until then the saga cannot be put in the mod: part 0 stops with `VIF1 UNPACK with masking` at flip 493 (a face of
  another size, Trunks's, 34160 against 68288 bytes) and the cutscenes of part 1 would show the wrong faces.
- **Part 2 stops on the DX disc itself** (`Unsupported unaligned word read at 0x0109D261`, in the DX's scripts 222 to 224): a port limit to find.
- Order: faces, then part 0 (the cutscene Trunks), then part 2.

## Part 0 bisected (2026-12-07)

`add_adventure.py --entries 2148:2438` now takes the DX's face region whole (`ZS2US_1.AFS`, the DX's layout; 291 entries), so the scripts' face values hold.
Headless runs of episode 8 part 0 on the retail disc with `data/mods/DX-Mod` plus the scripts (`work/adv/run_case.ps1`, result in `summary.tsv`):

| Mod folders | Result |
| --- | --- |
| `DX-Mod` alone (retail scripts) | plays: lost, rule 0, as the retail disc |
| DX disc itself, DX scripts | cleared, 3486 flips, scenes 217-218, rule 1, reward 556 |
| `DX-Mod` + scripts 216-224, with or without the face region, with or without `--copy 54.2=54.5` | stops at flip 493: `VIF1 UNPACK with masking` |
| `DX-Mod` + scripts 216-217 only | the same stop at 493 |
| the same, scene B's second cutscene pack (Future Gohan, 134 costume 2: value 45426) replaced by adult Gohan's (44642) | no stop at 493; a new failure at flip 652, `Unsupported unaligned word read at 0x00740072`, also seen with script 217 alone |

So **the faces were not the cause** of part 0's stop (the earlier guess). Scene B (217) loads two cutscene characters (4001: slot, pack, animation script):
slot 0 the DX's third Kid Trunks costume (value 44707) with Teen Gohan's animation script, slot 1 Future Gohan's second costume (renumbered 45426) with adult
Gohan's animation script. The first stop (493) comes from slot 1's pack drawn as a cutscene model (it works as a fighter in part 1's battle); the second
(652) is not located (see "Ruled out" below; the Trunks pack, or what else scene B loads: map 2476, camera 2633, texts 915, window face 2425, faces 2351 and 2208). Next: dump
the failing frame's display list (`BT2_RAM_DUMP`) for each, compare the DX disc's packs 127.k1 and 54.k2 with the mod's, and check the cutscene's use of part 17
(the character number, byte 61) and of the animation script against the renumbered pack.

### Ruled out for part 0's stop at flip 493 (2026-12-07, each run on the retail disc with `DX-Mod` plus the scripts 216 to 224, headless)

Still 493 with: all 760 DX scripts; the face region whole; the DX's whole third Kid Trunks pack (`--copy 54.2=54.5`) and Future Gohan's whole second pack (`--copy 127.1=134.4`,
its character number unchanged at 127, so the renumbering is not the cause); the DX's animation scripts of both cutscene characters; the DX's `Demo_EN.pak` (file 13259, the one the map's
setup loads); 357 of the DX's story model files (`ZS2US_2` entries 2111 to 3000 that differ). The pack sizes are within the original's largest pack (954,560 bytes), so no
fixed buffer is overrun by size. The unsupported word `0x70000C28` is in none of scene B's files nor in RAM before the frame: the display list is built wrongly at run time.
**Control: the whole DX data as one mod on the retail disc (`data/mods/DX`) clears part 0 exactly as the DX disc does (3486 flips), also stacked with `DX-Mod`.** So the cause is
data the DX holds that none of the above covers; the remaining ones are the fighter files of other characters (`ZS2US_2` 30985 to 32244, the retail's versions used by the scene) and
the `ZS2US_1` entries 800 to 2147 and after 2439 whose size differs (menus, portraits). Next: add the DX's `ZS2US_2` fighter files of the scene's characters one group at a time
(Trunks 54, Gohan 5, 47, Future Gohan 127: all nine files of each), then the `ZS2US_1` size-different entries by range, to the failing configuration until part 0 clears.

Last run of the day: adding the DX's nine files of Kid Trunks (54) on top of the failing configuration stops the port at its start (2 s, `Unsupported or out-of-bounds guest memory access`, before any scene), so those
files cannot simply be laid over the mod's own costume packs of 54; the fighters 5, 47 and 48 were not tried alone. Part 0 remains open; the control (`data/mods/DX` alone clears it) says the data to find is in the DX
files not yet added.

Also ruled out (same day): the DX's non-pack files (k 6 to 8) of fighters 54, 5 and 47, the costume packs of 47, 5 and 54 (k 0 and 1) laid over the mod's. Laying the size-different `ZS2US_1`
entries 800 to 2147 and 2439 to 2800 (menus, portraits) over it stops the port at its start (those entries belong with the original's code and screens). Part 0 stays open; the
adventure replacements are not in the mod.

### Same crash site as the Yamcha report (2026-12-07)

Putting the DX's whole `ZS2US_1.AFS` (a hard link to `data/mods/DX/DATA/ZS2US_1.AFS` as a mod folder) with `DX-Mod` on the retail disc, part 0 fails with `Unsupported unaligned word read at
0x00740072` and `Last guest branch: from 0x261C34 to 0x28BB60` (ra 0x261C3C): **the same branch as the user's pause-menu crash with Yamcha's fifth costume** (read at `0x00000005`, same branch), so a
common function, `FUN_0028BB60` (0x28BB60 to 0x28BC04: it tests the global at gp-0x409C and its argument, then walks a structure), is reached with a bad pointer in both. Adding to it the DX's story model files
(`ZS2US_2` 2111 to 3000) or the DX's own `progress_chara_param.dat` changes nothing. Next: find what the caller at 0x261C34 passes (the chain of calls before it with `BT2_CALLS_LOG`/`BT2_PHASE_STOP=28BB60`,
registers a0 and the structure it walks) in both failures; the cause may be one bug that also explains the Yamcha crash and part 0.

### What `FUN_0028BB60` is (2026-12-07)

The caller `FUN_00261BF0` (0x261BF0 to 0x261D0C) is a teardown: it walks an array of 16-byte entries (global at 0x388D48: pointer at +0, entry count at +0xC, a second array at +4 with 0x30-byte
entries holding two pointers at +0x28 and +0x2C), calls `func_28BB60` with each entry's pointer at +0xC, and then with the two arrays' own pointers, zeroing each as it goes. With the test of the global at
gp-0x409C first and a loop over a block, `0x28BB60` is the game's **memory release** (a heap free). Both failures (the unaligned read at `0x00740072` in part 0, at `0x00000005` with Yamcha's fifth
costume) are therefore a free of a block whose header was overwritten: **heap corruption by a buffer written past its end**. `0x00740072` is the UTF-16 text "r", "t" (`72 00 74 00`): something wrote
text over the heap's bookkeeping. The cause is a file loaded into a buffer smaller than the file (a size taken from a table that is not the rebuilt archive's), or a file loaded twice. Nothing identifies which file yet.
The Yamcha crash not repeating after the rebuild of 2026-12-07 does not prove it is gone: a different layout of the same corruption may land elsewhere. Next: log each disc read with its destination and size
(`BT2_DISC_READ_LOG` already writes offsets) next to the heap allocation sizes the game requests, and find the read whose size exceeds its buffer; compare with the DX disc run, where the same reads fit.

### Part 0 bisected to one file (2026-12-07, headless, retail disc)

A passing base was found: the DX's whole `ZS2US_1.AFS` (a mod folder holding a hard link to `data/mods/DX/DATA/ZS2US_1.AFS`) + the DX's fighter files `ZS2US_2` 30985 to 32244 as entries + its story models
(2111 to 3000) + its own `progress_chara_param.dat` clears part 0 as the DX disc does (3486 flips, scenes 217-218, rule 1, reward 556). `data/mods/DX-Mod` laid on top of it fails with the heap crash
(`Unsupported unaligned word read at 0x00740072`). Splitting DX-Mod by file kind and index range (`work/adv/split_mod.py`, local) gives **one file: `31473_Trunks_5_3p.pak`, DX-Mod's added third costume of Kid
Trunks** (the original's first pack with the DX's parts 0 to 11). Everything else in DX-Mod (the other costume packs, the new fighters 134 to 139 and 98, the helpers, the record patches, the roster files)
passes on top of that base. So a *hybrid* costume pack, which works in a fight, corrupts the heap when the story scene loads it as a cutscene character (the same family as the Yamcha pause crash with a
hybrid fifth costume). Mixed layouts do not work yet: a whole-file `ZS2US_1` plus entry mods of the same archive stops the port at start, and the retail `ZS2US_1` with the renumbered scripts still stops
at flip 493 even with the DX's whole Trunks pack in the 31473 slot, so there is a second, separate cause in the retail `ZS2US_1` entries (not the scripts, faces or models). Next: (1) read the hybrid
pack's parts beyond 11 against the DX pack's (sizes and the part table at the head of the pack) to see what the cutscene loader sizes by; (2) find the `ZS2US_1` entries the passing base has and the retail
lacks, by the same bisection with entries instead of the whole file (the passing base split into index ranges laid on the retail archive).

### The cause found: a story script loads a file into a buffer sized by the entry's base size (2026-12-07)

Everything above is explained by one rule, found by experiment (headless, part 0, retail disc):
- raw DX scripts (127 and 128 left as the DX numbers) + `DX-Mod` + the DX's whole Trunks pack in `31473`: **clears** (rule 1, reward 556, as the DX disc);
- the same with the scripts renumbered to 134 and 135 (whose entries are the spare fighters' 30 KB placeholders on the base disc): stops at flip 493, even with the DX's raw Future Gohan pack in the entry;
- the same with that pack in an entry whose base size is 954,560 bytes (`--copy 127.1=0.5`): **runs through**;
- DX-Mod's hybrid third Kid Trunks costume (`31473`, base entry 582,336 bytes, hybrid 951 KB): heap corruption, but the DX's raw pack of the same size in the same entry passes.
So the loader of a script's file reserves **the entry's base size rounded up to a power of two** (30 KB overflows with 900 KB; 582 KB reserves 1 MB), and the spare fighters' placeholders and the hybrids (whose
parts are larger than the base entry's) overflow it into the heap. The same family explains the user's Yamcha pause crash (a hybrid fifth costume in a small placeholder) that stopped repeating after a rebuild.
**The fix in the data** (`tools/mods/add_adventure.py --safe-packs <base.iso> --costumes <costumes.txt>`, run by `build_dx_mod.py`): each file a script loads of a renumbered fighter (packs 0 to 5, animation scripts 8) or of
a costume past the base disc's count is copied whole into an unused placeholder pack of the base disc (a costume past a fighter's count, not one of the mod's) whose base size rounds up to a power of two large enough,
and the scripts' values point there (113 files, 96 MB for the 760 scripts). Result on the retail disc with the rebuilt mod: **Trunks part 0 clears (rule 1, reward 556) and part 1 clears (rule 1, rewards 557-464), both as the DX
disc does**; part 2 stops as on the DX disc (`Unsupported unaligned word read at 0x0109D261`: a limit of the port, to find). The DX's face packs (`--entries 2148:2438`) were not needed for these parts to run, but the
scripts name them by the DX's layout, so they stay. The whole story is being swept against the DX disc's results.

### The whole story swept with the adventure in the mod (2026-12-07, headless, retail disc, `tools/mods/build_dx_mod.py` into a folder of `work/`)

All 200 parts with a start (`story_sweep.py --episodes 0-24 --jobs 6`), then the failing ones again on the DX disc itself and with the mod after the story models were relocated (`add_adventure.py` now also copies the DX's
story models `E_*.pak`, `Tora` and the like, entries 2111 to 2999 that differ and that a script names, into safe placeholders, keeping the two big maps at their entry). Result: **169 parts run to their end (77 cleared, 92 lost with
the CPU on both sides, as the sweep scores them), 12 stop on the DX disc itself in the same way (ten `Unsupported unaligned word read at 0x0109D261`, one frame budget, one VIF1 DMA data outside RAM): limits of the port, not
of the mod; 19 fail only with the mod**: episode 3 parts 0 and 1, episode 4 part 19, episode 6 part 4, episode 9 part 2, episode 11 part 4, episode 16 parts 1 and 5 to 10, episode 18 parts 0 to 4, episode 19 part 2
(mostly `Unsupported or out-of-bounds guest memory access` in the relocation of a pack's parts, `FUN_00286568`, at the start of the part). They come in episodes, so a character or model each episode's scripts use is missing or
too large for its buffer; episode 3's scripts name `Tora` (entry 2179, 256 bytes on the base disc, 747,536 on the DX), relocated and still failing, so the loader may take its size from somewhere else for those files.
The 19 are listed in `work/adv/only_mod_fail.txt` (local). Not copied into the user's `data/mods/DX-Mod` yet: it would crash in those parts, where the original game does not.
Also found: the DX executable differs from the retail one in 9 bytes (five data bytes at 0x36F990 to 0x36F99A and four after the program segments), which a mod cannot carry; their meaning is unknown.

### Installed in the mod (2026-12-07)

`build_dx_mod.py` now also takes, besides the scripts, the faces and the safe copies: the DX's story models (`ZS2US_2` 2111 to 2999 that differ, kept at their entry), the DX's changed story maps and voices
(`ZS2US_1` 2439 to 13233, entry 0 to 32) and its dialogue texts and scene pictures (`ZS2US_1` 793 to 2147, names `TXT` and `SCR` only: not the select screen's pictures). Part 3,0 and fifteen more parts needed the maps
(`MAP_*` of entries 2439 and up): a script names the DX's map by index. Final sweep of the 200 parts on the retail disc with this mod: **185 run to their end (83 cleared, 102 lost with the CPU on both sides),
12 stop as they also do on the DX disc (limits of the port, ten of them `Unsupported unaligned word read at 0x0109D261`), 3 fail only with the mod: episode 6 part 4 (frame budget), episode 9 part 2 and episode 19 part 2
(`out-of-bounds guest memory access` in a pack's relocation)**. No part fails that did not already fail in the first sweep. The mod is installed as `data/mods/DX-Mod` (707 MB, the previous one kept outside
`data/mods`, in `work/adv/DX-Mod-before`). Not yet seen by the user: the scenes' look (costumes, faces, texts) is unchecked, only that the parts run and score as the DX disc's do.

### The user's try: the teams are wrong (2026-12-07) and the automation

In play the pre-battle screens show the wrong fighters (Saiyan saga: Pan where Nappa should be, Cooler's first form where Kid Gohan; Trunks: Super Baby 1 for Trunks and Mecha Frieza for Future Gohan), and the new
fighters in a fight (Goku Early) keep the techniques and voices of other fighters (an Ozaru's voice, Mecha Frieza's moves) while the models and cutscenes are right. **Cause (measured, not yet fixed):** the fighters a story
battle loads are not the DX's. `tools/mods/story_compare.py` compares the `Fight: side N loads fighter F, costume C` lines of two sweeps that keep their logs (`BT2_SWEEP_KEEP=1`; for the DX disc add a hook-only mod,
a folder with a `mod.txt` and a `costumes.txt`, so the log lines exist). On episodes 0 and 8 only 5 of 20 parts load the same fighters as the DX disc, e.g. episode 0 part 6: the DX loads fighter 107 (its Goku Early,
costume 2) and 13 (costume 6); the mod loads 32 (costume 6) and 86 (costume 3). The fighter numbers are therefore **not** taken straight from the scripts' words: they go through a table that the DX reordered and
that this mod leaves as the original has it (the select screen's roster, `ZS2US_1` entry 1351 part 10, 84 slots of 0x2C bytes, which the DX orders differently; the story's team words probably name roster slots). Needed: find
which script words are slots (compare the DX's and the mod's words of a part against the fighters the DX disc loads), then translate each DX slot to the fighter's number in this mod (the new fighters at 134 to 139 and
98, costumes as the mod numbers them) and keep the original's roster order for the select screens (the user's rule: no visible reordering). The face region taken whole from the DX also changes the game's own face lookups
(the pre-battle portraits come out wrong): the scripts' face values should be translated to the retail face entries instead of replacing the region (the DX's new faces placed in free entries). Until then the adventure
is **not installed**: `data/mods/DX-Mod` is the mod before it (the one with the new fighters and costumes), and the one with the adventure is `work/adv/DX-Mod-adventure` (local, not for play).

### The teams: found and mostly fixed (2026-12-07, later)

**Cause of the wrong teams:** a number in a script's table (GSDT) is shared by every command that names it. The relocation to safe placeholders had rewritten the table word itself, so the battle record
(which names a fighter and costume by the same file number: `0x3B26E8`, word +0x20 the file, +0x2C the fighter, +0x30 the costume) pointed at the placeholder's fighter (a Pan, a Cooler's first form).
**Fix (`tools/mods/add_adventure.py`, `retarget`):** the table keeps its words; the cutscene loads (commands 4001 slot, pack and animation script; 4005 the face; 1009 the lead character's model) get a NEW word appended
to the table (the table grows by padding to 16 bytes, the section and the header's end offset are updated) and their argument points there. Only the file numbers of the DX's new fighters are renumbered
in place (127 to 134 and so on: 107 is 136 in the mod, which is what the battle record must say). The same story models, maps, texts and voices as before are taken.
**Measured with `tools/mods/story_compare.py`** (episodes 0 and 8, the `Fight:` lines of both runs): 14 of 20 parts load exactly the fighters and costumes the DX disc loads, and the other differences in episode 0
are the intended renumbering (the DX's fighter 107 is 136 here). Open: the Trunks parts (8,0 stops at flip 493 again; 8,1 depends on the faces below) and part 0,15.
**Faces:** the face packs cannot be moved into the `ZS2US_2` placeholders (the face loader takes `ZS2US_1` entries only: part 8,1 and 0,15 fail with an out-of-bounds access when its values name `13234 + n`), and
taking the DX's whole region (`--entries 2148:2438`) reorders the game's own face lookups (the pre-battle portraits come out wrong). Next: find unused entries of `ZS2US_1` large enough (the original face region
has duplicates and blank entries) and put the faces the scripts name there, or find the game's table from fighter to face and extend it.

### Option 3 result and the data-level check (2026-12-07, evening)

The face region of the DX is taken whole again (`--entries 2148:2438`): the wrong portraits of the pre-battle screen were the wrong fighters (the teams), not the faces, and with the teams fixed the enemies match
the DX disc's in 19 of 20 parts of episodes 0 and 8 (`tools/mods/story_compare.py`, the DX's new fighters translated to their extra-slot numbers; side 0 is the sweep starter's pick and is not judged).
`tools/mods/verify_adventure.py <retail.iso> <dx.iso> <mod>` resolves every file a script loads (4001 packs and animations, 4002 maps, 4003 cameras, 4004 texts, 4005 faces, 4006 windows, 1009 lead models) from the
DX's scripts and from the mod's and compares the bytes: **faces 1003 of 1004 identical, maps 584 of 584, cameras 507 of 507, texts 533 of 533, windows 499 of 499**; packs 645 of 1691 and animation scripts 1427 of 1691 identical, the rest
differ because the mod keeps the original's costume models and move scripts where the DX changed them (the user's rule: no changed techniques; the DX's skins for existing costumes are not taken yet, DX_MOD_PLAN step 1).
Not matching yet: Trunks part 0 (stops at flip 493 in scene B although every load of scripts 216 to 218 is identical to the DX's) and the battle settings of at least Trunks part 1 (the record's words +8 and +0xC, the
DX has 4 and 1, the mod 0 and 0: they come from neither the script's table, nor `Demo_EN.pak`, nor `Menu.pak`, nor the 9 changed bytes of the DX executable as far as tried), so rule 1 ("won when the time runs out")
and the time limit are missing there. A picture comparison at fixed flips is useless (the two runs drift apart); the dialogue captures need an event, not a flip. The adventure stays out of `data/mods/DX-Mod`.

### Trunks parts 0 and 1 clear as on the DX disc, and why (2026-12-07, night)

Growing a script's value table breaks it (the game reads a battle's rule and time limit relative to the table's end: with the table grown, part 1 lost its rule 1), and changing a word everywhere it appears turns the
battle record's fighter into the placeholder's. The way that works (`add_adventure.py`, `retarget`): the words that a COMMAND names (loads, and the constants the script machine uses to load, op 0 and op 8) are
pointed in place at the relocated file; the words no command names (the battle record, read by position) keep the file number that says who fights and only get the renumbering (127 to 134 ...). Placement of
each file as before (the smallest free placeholder pack whose buffer, the base size rounded up to a power of two, holds it). Result: **part 0 clears (rule 1, reward 556) and part 1 clears (rule 1, rewards 557-464), as on the DX disc**.
The whole story is being swept on the DX disc and with this mod (`work/adv/run_full.ps1`, 4 jobs, low priority) to compare every part's result and fighters.
