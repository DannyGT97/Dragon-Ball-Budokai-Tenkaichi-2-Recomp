# The DX mod on the original game

The user's aim (2026-12-05): from the Budokai Tenkaichi 2 DX V1.04 mod, the fresh content on top of the original game, and the original
game respected in everything else. The mod loader is [MODS_PLAN.md](MODS_PLAN.md); the analysis of the DX disc is there too.

## The rules (the user's words, 2026-12-05)

- **Never replace an existing character.** A DX costume pack holding another character than the original slot (31 of them: the
  Great Ape's slot holding a Goku, GT Goku, Celipa, Future Gohan) is not taken. Such characters would need new slots: see "Later".
- **No changed techniques.** The original parameters, move lists, animations and effects stay (the DX changes them in 302 costume
  packs and nearly every character's `anm.pak` and `eff.pak`).
- **Skins yes:** a DX skin for the same character, on the same skeleton, replaces that costume's model, textures and faces.
  More costumes or skins that do not overwrite another one: welcome.
- **The adventure mode's changed stages yes**, its opponents the original ones.
- **Voice fixes yes, where a dialogue uses them** (the adventure mode, the fights' lines), as long as they change no character.
- **Menus, logo and films: not wanted.**

## Steps

1. **Skins** (`tools/mods/build_afs_mod.py --skins`): `ZS2US_2.AFS` as the original, with in each costume pack of the same
   character (its English move list shares a move with the original's) and the same skeleton (part 1) the DX's parts 0 to 11. Check:
   fights of several characters against the original disc, pictures (the DX's look) and RAM (the original move names).
2. **Adventure replacements and stages:** decode each battle's stage, fighters, costumes, forms, AI, health and related dialogue; list
   all DX changes by saga, distinguish renumbering from plot changes, then put the requested replacements into the retail-based mod.
   Analysis is tracked in [ADVENTURE_PLAN.md](ADVENTURE_PLAN.md); its first pass and limitations are recorded there.
3. **Voice fixes:** the DX's changed voice files (the characters' `*.adx` and `Voice_*.pak`, the narrator's) sorted into fixes of
   existing lines (the same line, a better take, e.g. the Cells' own voices) and lines for the DX's new moves (not wanted: their moves
   are not taken); the fixes taken with their lip movements (costume parts 48 to 247).
4. **New slots (done 2026-12-06, [adding fighters](../../guides/ADDING_FIGHTERS.md)).** Characters and costumes the DX adds by replacing others would need slots of their own: more costumes per
   character and more characters in the roster: [ROSTER_PLAN.md](ROSTER_PLAN.md) (the tables found 2026-12-06, archive entries in
   mods, a test costume for Kid Gohan, reserve slots).

## The loader's proof (2026-12-05)

A test mod with Raditz's and Nappa's entries taken whole from the DX (`build_afs_mod.py --take "^(Raditz|Nappa)_"`, folder
`data/mods/DX-Raditz-Nappa`, local) on the retail disc, CPU fight Raditz (fighter 13) against Nappa (15), headless: the RAM at field
1,900 holds the DX's move names ("Double Sunday", "Begone!", "Bomber DX") and none of the original's ("Full Power Energy Blast
Volley", "Chou Makouhou"); without the mod the opposite. The DX's models show (Nappa's armour). Fighter numbers were found with
`BT2_DISC_READ_LOG` (each disc read's offset), mapped to the archive's entries: 13 Raditz, 14 Saibaman, 15 Nappa, 17 Vegeta (Scouter).

## Next, asked 2026-12-06: the adventure's coherence

Step 2 gets its first target: **The Story of Trunks**, where the DX puts Future Gohan in place of the adult Gohan (with Trunks's matching skin). The
method: decode the scripts' fields (stage, opponents, costumes), list every change the DX makes in each saga against the original, then apply them with
the new fighters' numbers (134/135 for Future Gohan). Also to settle first: how the DX orders Goku (Early, Mid, End) and where it puts the Super Saiyan 4
of Goku (R) against GT Goku's. Details in [the handoff](../../progress/ACTIVE_PASS.md).

