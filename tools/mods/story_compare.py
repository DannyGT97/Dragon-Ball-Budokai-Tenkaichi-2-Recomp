"""Compare the fighters each story part's battle loads (the 'Fight:' lines of the kept logs) between two sweep folders under work/adv.
    python tools/mods/story_compare.py <DX disc folder> <mod folder>

Sweeps keep their logs with BT2_SWEEP_KEEP=1; for the DX disc add a hook-only mod (a folder with a mod.txt and a costumes.txt) so the game writes the 'Fight:' lines.
The DX's new fighters are translated to the numbers they have in the mod's extra slots. Side 0 is the player's pick in a sweep (its starter takes the first
fighters of the select list), so the verdict is about side 1, the enemy the script names; side 0 is listed when it differs.
"""
import glob
import os
import re
import sys

RENUMBER = {107: 136, 108: 137, 121: 138, 127: 134, 128: 135, 109: 139}


def fights(folder):
    out = {}
    for path in glob.glob(f'work/adv/{folder}/e*.log'):
        key = tuple(int(x) for x in re.match(r'e(\d+)-p(\d+)', os.path.basename(path)).groups())
        found = []
        for line in open(path, encoding='utf-8', errors='replace'):
            m = re.search(r'Fight: side (\d) loads fighter (\d+), costume (\d+)', line)
            if m:
                side, fighter, costume = (int(x) for x in m.groups())
                found.append((side, RENUMBER.get(fighter, fighter), costume))
        out[key] = found
    return out


a, b = fights(sys.argv[1]), fights(sys.argv[2])
identical = enemy = 0
for key in sorted(a):
    x, y = a[key], b.get(key, [])
    if x == y:
        identical += 1
        enemy += 1
        continue
    if [e for e in x if e[0] == 1] == [e for e in y if e[0] == 1] and y:
        enemy += 1
        continue
    print(key, '\n  DX :', x, '\n  mod:', y)
print('parts compared', len(a), '; identical', identical, '; enemy side identical', enemy)
