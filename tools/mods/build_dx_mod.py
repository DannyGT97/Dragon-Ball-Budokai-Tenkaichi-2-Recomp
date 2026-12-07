"""Builds the one DX mod of the port: what the Budokai Tenkaichi 2 DX V1.04 disc adds to the original game, in data/mods/DX-Mod.

    python tools/mods/build_dx_mod.py <retail.iso> <dx.iso> [--folder data/mods/DX-Mod]

Everything the project takes from the DX goes here, by the rules of docs/plans/mods/DX_MOD_PLAN.md (no character or costume of the
original replaced, no changed techniques): tools/mods/add_fighters.py for the fighters (Raditz and Nappa as the DX has them, the DX's
fighters that replace others there as new fighters in the reserve slots) and tools/mods/add_costumes.py for the extra costumes.
Add each new piece to FIGHTERS, SLOTS or SAME below and run this again: the folder is built from nothing.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TITLE = ('Budokai Tenkaichi 2 DX, added to the original game: Raditz and Nappa as the DX has them; Future Gohan, Goku (Early), '
         'Goku (Mid), Fasha and Goku (GT) as new fighters in the extra slots; the DX\'s extra costumes (no character or costume replaced).')
# <name in the DX disc>:<its number there>=<spare fighter number of the original game (134 to 139)>
FIGHTERS = ['Future_Gohan_0:127=134', 'Future_Gohan_1:128=135', 'Goku_0:107=136', 'Goku_1:108=137', 'Goku_2:121=138', 'Celipa:109=139',
            'GT_Goku_0:98=98']  # 98: the original's "Delete Character" (no roster, no save record), in place
# A reserve slot: the DX disc's numbers of the forms it switches between.
SLOTS = ['127:128', '107', '108:121', '109', '98:75:77']
# Characters of the original game the DX changes and the mod takes whole (moves, models, voices).
SAME = ['Raditz', 'Nappa']
# The DX's helper models in the original's placeholder fighters 130 to 133: GT Goku's parameters name 131 (and 133, 130) and the game loads that
# fighter's pack mid-fight, a placeholder in the original (the user's crash in his rush attack, 2026-12-06).
HELPERS = [130, 131, 132, 133]

# Fighters whose costumes are not added to: the DX's own other characters in those numbers (added as new fighters above).
NOT_COSTUMES = [107, 108, 109, 121, 127, 128]
# Costumes (fighter, number 1 to 6 as in the DX) whose models stop the port: the game's display list names a bad address (see the guide).
DROP = [(13, 5), (38, 6)]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('retail', type=Path)
    parser.add_argument('dx', type=Path)
    parser.add_argument('--folder', type=Path, default=HERE.parents[1] / 'data/mods/DX-Mod')
    args = parser.parse_args()
    if args.folder.exists():
        shutil.rmtree(args.folder)
    run = lambda *words: subprocess.run([sys.executable, *map(str, words)], check=True)
    run(HERE / 'add_fighters.py', args.retail, args.dx, args.folder, *FIGHTERS,
        *[a for s in SLOTS for a in ('--slot', s)], *[a for n in SAME for a in ('--same', n)], *[a for n in HELPERS for a in ('--helper', n)], '--title', TITLE)
    run(HERE / 'add_costumes.py', args.retail, args.dx, args.folder,
        *[a for n in (13, 15) for a in ('--whole', n)], *[a for n in NOT_COSTUMES for a in ('--skip', n)], *[a for f, c in DROP for a in ('--drop', f'{f}:{c}')])
    # The adventure mode: the DX's 760 battle scripts with the fighter files renumbered to the numbers of the extra slots, the DX's face packs, and the files the scripts load whole
    # into unused placeholder entries (docs/plans/mods/ADVENTURE_PLAN.md).
    run(HERE / 'add_adventure.py', args.dx, args.folder, 33, 792, '--safe-packs', args.retail, '--costumes', args.folder / 'costumes.txt', '--entries', '2148:2438', '--models', '2111:2999',
        '--changed', '0:32', '--changed', '793:2147:TXT,SCR', '--changed', '2439:13233')


if __name__ == '__main__':
    main()
