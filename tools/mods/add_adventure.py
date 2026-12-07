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


def safe_copies(args, mapping, archive, handle, second):
    """{script value: new value} after copying each file the scripts use that a mod cannot leave at its entry (the files of a renumbered fighter: packs 0 to 5 and animation scripts 8; costume
    packs past the base disc's count; the story models E_*.pak of the modified disc that differ from the base disc's) whole into the smallest unused placeholder pack of the base disc large enough."""
    wanted = set()
    for index in range(args.first, args.last + 1):
        offset, size = archive.entries[index]
        handle.seek(archive.base + offset)
        data = handle.read(size)
        found = gsdt(data)
        if not found:
            continue
        for at in range(found[0], found[0] + found[1] - 3, 4):
            entry = struct.unpack_from('<i', data, at)[0] - 13234
            x = entry - 30985
            if 0 <= x < 9 * 140 and (x % 9 < 6 or x % 9 == 8):
                wanted.add(entry)
    base, base_handle = Archive(args.safe_packs, 'DATA/ZS2US_2.AFS'), open(args.safe_packs, 'rb')
    base_handle.seek(base.base + base.entries[2170][0])
    records = base_handle.read(base.entries[2170][1])

    def differs(entry):
        if base.entries[entry][1] != second.entries[entry][1]:
            return True
        base_handle.seek(base.base + base.entries[entry][0])
        handle.seek(second.base + second.entries[entry][0])
        return base_handle.read(base.entries[entry][1]) != handle.read(second.entries[entry][1])

    needed = set()
    for entry in wanted:
        x = entry - 30985
        if 2111 <= entry < 3000:
            if differs(entry):
                needed.add(entry)
        elif x // 9 in mapping or (x // 9 < 130 and x % 9 < 6 and x % 9 >= records[16 * (x // 9) + 9]):
            needed.add(entry)
    counts = {}
    if args.costumes and args.costumes.exists():
        for line in args.costumes.read_text(encoding='ascii').splitlines():
            words = line.split()
            if len(words) == 2 and words[0].isdigit() and words[1].isdigit():
                counts[int(words[0])] = int(words[1])
    free = []
    for fighter in range(130):
        have = max(records[16 * fighter + 9], counts.get(fighter, 0))
        for k in range(have, 6):
            free.append((base.entries[30985 + 9 * fighter + k][1], 30985 + 9 * fighter + k))
    free.sort()
    zs2 = args.folder / 'DATA/ZS2US_2.AFS'
    zs2.mkdir(parents=True, exist_ok=True)
    values = {}
    for source in sorted(needed, key=lambda n: -second.entries[n][1]):
        offset, size = second.entries[source]
        # The buffer of an entry seems to be its size rounded up to a power of two (a 582 KB entry holds 951 KB; a 30 KB one overflows with 900 KB: see the plan).
        fit = next((item for item in free if 1 << (item[0] - 1).bit_length() >= size), None)
        if fit is None:
            if source >= 2111 and source < 3000:  # A big story file (a map): kept at its own entry, as the modified disc has it.
                handle.seek(second.base + offset)
                (zs2 / f'{source}_{second.names[source]}').write_bytes(handle.read(size))
                over = size > 1 << (base.entries[source][1] - 1).bit_length()
                print(f'entry {source} ({size} bytes) kept at its entry' + (' (LARGER than its base buffer)' if over else ''))
                continue
            raise SystemExit(f'no unused placeholder entry is large enough for {second.names[source]} ({size} bytes)')
        free.remove(fit)
        target = fit[1]
        handle.seek(second.base + offset)
        (zs2 / f'{target}_{second.names[target]}').write_bytes(handle.read(size))
        values[13234 + source] = 13234 + target
        print(f'entry {source} {second.names[source]!r} ({size}) -> entry {target} (base size {fit[0]})'.encode('ascii', 'replace').decode())
    return values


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
    parser.add_argument('--safe-packs', type=Path, metavar='BASE_ISO', help='the files the scripts use of a renumbered fighter (costume packs and animation scripts) are copied whole into unused '
                        'placeholder entries of the base disc that are at least as large (a story script loads a file into a buffer sized by the base disc entry, which the spare fighters" '
                        'small placeholders overflow: docs/plans/mods/ADVENTURE_PLAN.md)')
    parser.add_argument('--models', action='append', default=[], help='<first>:<last>: the entries of ZS2US_2.AFS in that range that differ from the base disc (needs --safe-packs), kept at their entry: the story models, '
                        'which the scripts and the tables of the game name by number')
    parser.add_argument('--changed', action='append', default=[], help='<first>:<last>[:<name prefix>,...]: the entries of ZS2US_1.AFS in that range that differ from the base disc (needs --safe-packs), as the '
                        'modified disc has them (its story maps, texts and voices); a prefix list keeps only entries whose name starts with one of them')
    parser.add_argument('--costumes', type=Path, help='the costumes.txt of the mod: the placeholder packs it fills are not used')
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
    if args.safe_packs:
        values.update(safe_copies(args, mapping, archive, handle, second))
    for item in args.changed:
        words = item.split(':')
        first, last = int(words[0]), int(words[1])
        prefixes = tuple(words[2].split(',')) if len(words) > 2 else ()
        base_ones = Archive(args.safe_packs, 'DATA/ZS2US_1.AFS')
        count = 0
        with open(args.safe_packs, 'rb') as base_handle:
            for index in range(first, min(last, len(archive.entries) - 1) + 1):
                if prefixes and not archive.names[index].split('_', 1)[0] in prefixes:
                    continue
                offset, size = archive.entries[index]
                handle.seek(archive.base + offset)
                data = handle.read(size)
                base_handle.seek(base_ones.base + base_ones.entries[index][0])
                if base_ones.entries[index][1] != size or base_handle.read(size) != data:
                    (out / f'{index}_{archive.names[index]}').write_bytes(data)
                    count += 1
        print(f'{count} entries of {first} to {last} taken as the modified disc has them' + (f' (names {words[2]})' if prefixes else ''))
    for item in args.models:
        first, last = (int(x) for x in item.split(':'))
        base = Archive(args.safe_packs, 'DATA/ZS2US_2.AFS')
        zs2 = args.folder / 'DATA/ZS2US_2.AFS'
        zs2.mkdir(parents=True, exist_ok=True)
        count = 0
        with open(args.safe_packs, 'rb') as base_handle:
            for index in range(first, last + 1):
                if index == 2170:
                    continue
                offset, size = second.entries[index]
                handle.seek(second.base + offset)
                data = handle.read(size)
                base_handle.seek(base.base + base.entries[index][0])
                if base.entries[index][1] != size or base_handle.read(size) != data:
                    (zs2 / f'{index}_{second.names[index]}').write_bytes(data)
                    count += 1
        print(f'{count} story models of entries {first} to {last} taken as the modified disc has them')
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
