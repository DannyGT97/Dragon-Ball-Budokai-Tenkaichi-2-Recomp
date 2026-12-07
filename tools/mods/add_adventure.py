"""Writes a mod that takes a saga's battle scripts (GSC_*.gsc entries of ZS2US_1.AFS) from a modified disc, with the fighter files they name
renumbered to the port's numbers (docs/plans/mods/ADVENTURE_PLAN.md).

    python tools/mods/add_adventure.py <modified.iso> <mod folder> <first entry> <last entry> [--map 127=134 ...] [--copy 54.2=54.5 ...]

A script's values (section GSDT) hold file numbers of the game's archives: a fighter's costume pack, its animation script and so on, at
13234 + 30985 + 9 x fighter + k (k 0 to 8). The modified disc's fighters that the port holds under other numbers (the DX's Future Gohan 127 and
128 are 134 and 135; Goku (Early) 107, Goku (Mid) 108 and 121, Fasha 109 are 136, 137, 138, 139) are renumbered in each value; nothing else is
changed. --copy <fighter>.<k>=<fighter>.<k'>: a file of the modified disc used whole by the scripts (a costume pack of the scenes: the DX's third
costume of Kid Trunks is the Future Trunks of this saga, and a scene uses its parts that the mod's own third costume, the original's pack with the DX's model
only, lacks) is written over an unused placeholder file of the original (a costume pack past the fighter's count), and the scripts' value is moved there.
The entries go to <mod folder>/DATA/ZS2US_1.AFS/<index>_<name>.
"""
import argparse
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ps2recomp'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_afs import Archive  # noqa: E402

FIGHTER_FILES = 13234 + 30985
DEFAULT_MAP = {127: 134, 128: 135, 107: 136, 108: 137, 121: 138, 109: 139}


def gsdt(data):
    """(start, size) of the script's values, or None."""
    if data[:4] != b'GSCF':
        return None
    at = struct.unpack_from('<I', data, 4)[0]
    while at + 16 <= len(data):
        tag, head, size = data[at:at + 4], *struct.unpack_from('<2I', data, at + 4)
        if tag == b'GSDT':
            return at + head, size
        at += head + size
    return None


def renumber(data, mapping, values=None):
    """The script with each file number of a fighter in `mapping` moved to its new number; returns (data, how many values changed)."""
    found = gsdt(data)
    if not found:
        return data, 0
    start, size = found
    out, changed = bytearray(data), 0
    for at in range(start, start + size - 3, 4):
        value = struct.unpack_from('<i', out, at)[0]
        x = value - FIGHTER_FILES
        if values and value in values:
            struct.pack_into('<i', out, at, values[value])
            changed += 1
        elif 0 <= x < 9 * 140 and x // 9 in mapping:
            struct.pack_into('<i', out, at, FIGHTER_FILES + 9 * mapping[x // 9] + x % 9)
            changed += 1
    return bytes(out), changed


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('modified', type=Path)
    parser.add_argument('folder', type=Path)
    parser.add_argument('first', type=int)
    parser.add_argument('last', type=int)
    parser.add_argument('--copy', action='append', default=[], help='<fighter>.<k>=<fighter>.<k>: a file used whole, moved to a placeholder')
    parser.add_argument('--map', action='append', default=[], help='<modified disc number>=<port number> (default: the DX fighters of the mod)')
    parser.add_argument('--entries', action='append', default=[], help='<first>:<last>: entries of ZS2US_1.AFS taken as the modified disc has them '
                        '(the face packs, FCE_*.pak: 2148 to 2438; the scripts name them by index and the modified disc reordered them)')
    args = parser.parse_args()
    mapping = dict(DEFAULT_MAP)
    for item in args.map:
        left, right = item.split('=')
        mapping[int(left)] = int(right)
    archive, handle = Archive(args.modified, 'DATA/ZS2US_1.AFS'), open(args.modified, 'rb')
    out = args.folder / 'DATA/ZS2US_1.AFS'
    out.mkdir(parents=True, exist_ok=True)
    values = {}
    second = Archive(args.modified, 'DATA/ZS2US_2.AFS')
    for item in args.copy:
        (a, b), (c, d) = (side.split('.') for side in item.split('='))
        source, target = 30985 + 9 * int(a) + int(b), 30985 + 9 * int(c) + int(d)
        offset, size = second.entries[source]
        handle.seek(second.base + offset)
        zs2 = args.folder / 'DATA/ZS2US_2.AFS'
        zs2.mkdir(parents=True, exist_ok=True)
        (zs2 / f'{target}_{second.names[target]}').write_bytes(handle.read(size))
        values[13234 + source] = 13234 + target
        print(f'{second.names[source]} -> entry {target} ({second.names[target]}), scripts: {13234 + source} -> {13234 + target}')
    for item in args.entries:
        first, last = (int(x) for x in item.split(':'))
        for index in range(first, last + 1):
            offset, size = archive.entries[index]
            handle.seek(archive.base + offset)
            (out / f'{index}_{archive.names[index]}').write_bytes(handle.read(size))
        print(f'entries {first} to {last} taken whole')
    for index in range(args.first, args.last + 1):
        offset, size = archive.entries[index]
        handle.seek(archive.base + offset)
        data, changed = renumber(handle.read(size), mapping, values)
        (out / f'{index}_{archive.names[index]}').write_bytes(data)
        print(f'{index}_{archive.names[index]}: {len(data)} bytes, {changed} fighter files renumbered')


if __name__ == '__main__':
    main()
