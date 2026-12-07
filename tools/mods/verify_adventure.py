"""Check that the files the adventure's scripts load from the mod are the files the modified disc's scripts load (the faces, the cutscene characters' packs and animations, the maps, cameras and texts).

    python tools/mods/verify_adventure.py <retail.iso> <modified.iso> <mod folder> [--first 33 --last 792]

For every script, the commands that load a file (4001 slot, pack, animation script; 4002 map; 4003 camera; 4004 texts; 4005 face; 4006 the window; 1009 the lead model) are read from the
modified disc's script and from the mod's, in the same order; each pair is resolved to the bytes the game would get (the mod's entry where it has one, else the base disc's; the
modified disc's entry for the original script) and compared. A renumbered fighter's pack differs from the original only by its character number (a few bytes): counted as the same.
Prints one line per kind: pairs checked, identical, renumbered, different (with the first examples).
"""
import argparse
import collections
import glob
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ps2recomp'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import story_scenes  # noqa: E402
from compare_afs import Archive  # noqa: E402

LOADS = {4001: ((1, 'pack'), (2, 'animation')), 4002: ((0, 'map'),), 4003: ((0, 'camera'),), 4004: ((0, 'texts'),), 4005: ((1, 'face'),), 4006: ((0, 'window'),), 1009: ((0, 'lead model'),)}


def loads(data):
    """[(kind, value)] in the order of the script's commands (blocks by number)."""
    table = story_scenes.values(data)
    out = []
    for block, code in sorted(story_scenes.scene(data).items()):
        for op, args in code:
            for position, kind in LOADS.get(op, ()):
                if position < len(args) and 0 <= args[position][0] < len(table):
                    out.append((kind, table[args[position][0]]))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('retail', type=Path)
    parser.add_argument('modified', type=Path)
    parser.add_argument('mod', type=Path)
    parser.add_argument('--first', type=int, default=33)
    parser.add_argument('--last', type=int, default=792)
    args = parser.parse_args()
    one_r, two_r = Archive(args.retail, 'DATA/ZS2US_1.AFS'), Archive(args.retail, 'DATA/ZS2US_2.AFS')
    one_d, two_d = Archive(args.modified, 'DATA/ZS2US_1.AFS'), Archive(args.modified, 'DATA/ZS2US_2.AFS')
    handles = {'r': open(args.retail, 'rb'), 'd': open(args.modified, 'rb')}

    def read(which, archives, value):
        archive = archives[0] if value < 13234 else archives[1]
        index = value if value < 13234 else value - 13234
        if index >= len(archive.entries):
            return None
        offset, size = archive.entries[index]
        handles[which].seek(archive.base + offset)
        return handles[which].read(size)

    def served(value):
        name = 'ZS2US_1' if value < 13234 else 'ZS2US_2'
        index = value if value < 13234 else value - 13234
        hits = glob.glob(f'{args.mod}/DATA/{name}.AFS/{index}_*')
        return Path(hits[0]).read_bytes() if hits else read('r', (one_r, two_r), value)

    stats = collections.defaultdict(lambda: collections.Counter())
    examples = collections.defaultdict(list)
    for n in range(args.first, args.last + 1):
        original = read('d', (one_d, two_d), n)
        mine = served(n)
        if original is None or mine is None:
            continue
        try:
            a, b = loads(original), loads(mine)
        except Exception:
            continue
        if len(a) != len(b):
            stats['script']['different length'] += 1
            examples['script'].append(n)
            continue
        for (kind, x), (_, y) in zip(a, b):
            expected, got = read('d', (one_d, two_d), x), served(y)
            if expected is None or got is None:
                stats[kind]['missing'] += 1
            elif expected == got:
                stats[kind]['identical'] += 1
            elif len(expected) == len(got) and sum(1 for p, q in zip(expected, got) if p != q) <= 4:
                stats[kind]['renumbered'] += 1
            else:
                stats[kind]['different'] += 1
                if len(examples[kind]) < 3:
                    examples[kind].append((n, x, y, len(expected), len(got)))
    for kind in sorted(stats):
        counts = stats[kind]
        print(f'{kind:12} {sum(counts.values()):6} pairs: ' + ', '.join(f'{k} {v}' for k, v in counts.items()) + (f'  e.g. {examples[kind]}' if examples[kind] else ''))


if __name__ == '__main__':
    main()
