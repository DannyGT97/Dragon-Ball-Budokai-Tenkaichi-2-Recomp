"""Writes a mod that adds a modified disc's extra costumes to the base disc's fighters, replacing none (docs/plans/mods/ROSTER_PLAN.md).

    python tools/mods/add_costumes.py <base.iso> <modified.iso> <mod folder> [--whole <fighter> ...] [--skip <fighter> ...] [--drop <fighter>:<costume> ...]

The modified disc's progress_chara_param.dat (entry 2170 of ZS2US_2.AFS) gives some fighters more costumes than the base disc's
(Kid Gohan 3 -> 6); the base disc keeps placeholder packs for them (`<character>_4p.pak`..`6p`). For each costume past the base
disc's count, the base disc's 1st costume pack is taken with the modified disc's costume parts (0 to 11: model, textures, faces) in
place of its own: the parameters, move names, lip movements, animations, effects and voices stay the base disc's, so the character
plays as in the original game and looks as the modified disc shows him. A costume whose skeleton (part 1) is not the base disc's
is left out (another model: it would not fit the animations), and the costumes that remain are numbered one after another.
--whole: fighters whose packs a mod already holds whole from the modified disc (add_fighters.py --same): only their count is raised.
--drop: a costume (1 based, the modified disc's number) that stops the port, left out: the ones after it move up; of a fighter taken
    whole, the count stops before it.
--skip: fighters left out (the ones that are other characters on the modified disc, or added as new fighters).
Writes <mod folder>/DATA/ZS2US_2.AFS/<index>_<name>.pak (the packs), 2170_costumes.patch (the counts, byte 9 of each fighter's
16-byte record) and costumes.txt (`<fighter> <costumes>`: ee/mod_costumes.h offers them whatever the save's unlocks).
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_afs import Archive  # noqa: E402
from build_afs_mod import pack, parts  # noqa: E402

RECORDS = 2170
RECORD_SIZE = 16
FIRST_PACK = 30985  # Fighter n's six costume packs: 30985 + 9 n + k.
SKIN_PARTS = range(0, 12)


def read(archive, handle, index):
    offset, size = archive.entries[index]
    handle.seek(archive.base + offset)
    return handle.read(size)


def merge_costumes(path, counts):
    """costumes.txt keeps what other tools wrote: a fighter's line is replaced, the others stay."""
    known = {}
    if path.exists():
        for line in path.read_text(encoding='ascii').splitlines():
            words = line.split()
            if len(words) == 2 and words[0].isdigit() and words[1].isdigit():
                known[int(words[0])] = int(words[1])
    known.update(counts)
    path.write_text('# Fighters with costumes a mod adds: "<fighter> <costumes>" (runtime/ee/mod_costumes.h).\n'
                    + ''.join(f'{f} {c}\n' for f, c in sorted(known.items())), encoding='ascii')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('base', type=Path)
    parser.add_argument('modified', type=Path)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--whole', type=int, action='append', default=[])
    parser.add_argument('--skip', type=int, action='append', default=[])
    parser.add_argument('--drop', action='append', default=[])
    args = parser.parse_args()
    dropped = {tuple(int(x) for x in d.split(':')) for d in args.drop}
    base, modified = Archive(args.base, 'DATA/ZS2US_2.AFS'), Archive(args.modified, 'DATA/ZS2US_2.AFS')
    hb, hm = open(args.base, 'rb'), open(args.modified, 'rb')
    records_base, records_modified = read(base, hb, RECORDS), read(modified, hm, RECORDS)
    out = args.folder / 'DATA/ZS2US_2.AFS'
    out.mkdir(parents=True, exist_ok=True)
    patch, counts, added, left_out = ['# Costume counts of the fighters a mod adds costumes to (tools/mods/add_costumes.py): byte 9 of the record.'], {}, 0, []
    for fighter in range(130):
        have, wanted = records_base[fighter * RECORD_SIZE + 9], records_modified[fighter * RECORD_SIZE + 9]
        if wanted <= have or fighter in args.skip:
            continue
        first = FIRST_PACK + 9 * fighter
        total = min([wanted] + [c - 1 for f, c in dropped if f == fighter and fighter in args.whole])
        if fighter not in args.whole:
            own, first_offset = parts(read(base, hb, first))
            total = have
            for k in range(have, wanted):
                if (fighter, k + 1) in dropped:
                    left_out.append(f'{modified.names[first + k]} (fighter {fighter}): stops the port')
                    continue
                theirs, _ = parts(read(modified, hm, first + k))
                if len(theirs) != len(own) or len(own) < 12 or theirs[1] != own[1]:
                    left_out.append(f'{modified.names[first + k]} (fighter {fighter}): another skeleton')
                    continue
                merged = [theirs[i] if i in SKIN_PARTS else own[i] for i in range(len(own))]
                name = modified.names[first + total]  # The placeholder's place: costume number total + 1.
                (out / f'{first + total}_{name}').write_bytes(pack(merged, first_offset))
                total += 1
                added += 1
        if total > have:
            patch.append(f'# {modified.names[first][:-7]}: fighter {fighter}, {have} -> {total} costumes')
            patch.append(f'{fighter * RECORD_SIZE + 9} {total:02x}')
            counts[fighter] = total
    (out / f'{RECORDS}_costumes.patch').write_text('\n'.join(patch) + '\n', encoding='ascii')
    merge_costumes(args.folder / 'costumes.txt', counts)
    print(f'{len(counts)} fighters with more costumes, {added} packs written')
    for line in left_out:
        print('left out:', line)


if __name__ == '__main__':
    main()
