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


def cutscene_loads(data):
    """The indexes of the script's values that a cutscene character load (command 4001: slot, costume pack, animation script) names. Only those may be moved to another file: the same
    numbers elsewhere (the battle record) say which fighter and costume fight, and the game derives the fighter from them."""
    import story_scenes
    out = set()
    try:
        for code in story_scenes.scene(data).values():
            for op, args in code:
                if op == 4001:
                    out.update(index for index, _ in args[1:3])
                elif op == 4005:
                    out.update(index for index, _ in args[1:2])
                elif op == 1009:
                    out.update(index for index, _ in args[0:1])
    except Exception:  # A script the parser cannot read has no cutscene loads.
        pass
    return out


def renumber(data, mapping, values=None):
    """The script with each file number of a fighter in `mapping` moved to its new number, and each cutscene load (see cutscene_loads) of a file in `values` pointed at the new file
    through a NEW value appended to the script's table: a word of the table is shared by every command that names it, and the same number in the battle record says which
    fighter and costume fight. Returns (data, how many values changed)."""
    found = gsdt(data)
    if not found:
        return data, 0
    start, size = found
    out, changed = bytearray(data), 0
    originals = struct.unpack_from(f'<{size // 4}i', data, start)
    for at in range(start, start + size - 3, 4):
        value = struct.unpack_from('<i', out, at)[0]
        x = value - FIGHTER_FILES
        if 0 <= x < 9 * 140 and x // 9 in mapping:
            struct.pack_into('<i', out, at, FIGHTER_FILES + 9 * mapping[x // 9] + x % 9)
            changed += 1
    if values:
        out, more = retarget(bytes(out), originals, values)
        changed += more
    return bytes(out), changed


def retarget(data, originals, values):
    """Points each cutscene load whose original value is in `values` at a new value appended to the table; the sections after the table move down."""
    import story_scenes
    start, size = gsdt(data)
    section, gscd, a = None, None, struct.unpack_from('<I', data, 4)[0]
    while a + 16 <= len(data):
        tag, head, length = data[a:a + 4], *struct.unpack_from('<2I', data, a + 4)
        if tag == b'GSCD':
            gscd = a
        if tag == b'GSDT':
            section = a
        a += max(head + length, 16)
    if section is None or gscd is None:
        return data, 0
    out, extra, index_of = bytearray(data), [], {}
    gscd_head, gscd_size = struct.unpack_from('<2I', data, gscd + 4)
    a, end = gscd + gscd_head, gscd + gscd_head + gscd_size
    changed = 0
    while a + 16 <= end:
        tag, head, length = data[a:a + 4], *struct.unpack_from('<2I', data, a + 4)
        if tag == b'GSAC':
            code, k = a + head, 0
            while k < length // 4:
                word = struct.unpack_from('<I', data, code + 4 * k)[0]
                k += 1
                if not word:
                    continue
                op, count = word >> 16, (word >> 8) & 0xFF
                for j in range(count):
                    if k >= length // 4:
                        break
                    arg_at = code + 4 * k
                    arg = struct.unpack_from('<I', data, arg_at)[0]
                    index = arg >> 8
                    wanted = (op == 4001 and j in (1, 2)) or (op == 4005 and j == 1) or (op == 1009 and j == 0)
                    if wanted and 0 <= index < len(originals) and originals[index] in values:
                        new_value = values[originals[index]]
                        if new_value not in index_of:
                            index_of[new_value] = size // 4 + len(extra)
                            extra.append(new_value)
                        struct.pack_into('<I', out, arg_at, (index_of[new_value] << 8) | (arg & 0xFF))
                        changed += 1
                    k += 1
        a += max(head + length, 16)
    if not extra:
        return data, 0
    table_end = start + size
    pad = (-(size + 4 * len(extra))) % 16
    block = struct.pack(f'<{len(extra)}i', *extra) + bytes(pad)
    out[table_end:table_end] = block
    struct.pack_into('<I', out, section + 8, size + len(block))
    struct.pack_into('<I', out, 8, struct.unpack_from('<I', data, 8)[0] + len(block))
    return bytes(out), changed


def safe_copies(args, mapping, archive, handle, second):
    """{script value: new value} after copying each file the scripts use that a mod cannot leave at its entry (the files of a renumbered fighter: packs 0 to 5 and animation scripts 8; costume
    packs past the base disc's count; the story models E_*.pak of the modified disc that differ from the base disc's) whole into the smallest unused placeholder pack of the base disc large enough."""
    wanted, faces = set(), set()
    for index in range(args.first, args.last + 1):
        offset, size = archive.entries[index]
        handle.seek(archive.base + offset)
        data = handle.read(size)
        found = gsdt(data)
        if not found:
            continue
        cutscene = cutscene_loads(data)
        for at in range(found[0], found[0] + found[1] - 3, 4):
            if (at - found[0]) // 4 not in cutscene:
                continue
            raw_value = struct.unpack_from('<i', data, at)[0]
            if args.faces and 2148 <= raw_value <= 2438:
                faces.add(raw_value)
                continue
            entry = raw_value - 13234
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
    for face in sorted(faces):
        offset, size = archive.entries[face]
        fit = next((item for item in free if 1 << (item[0] - 1).bit_length() >= size), None)
        if fit is None:
            raise SystemExit(f'no unused placeholder entry is large enough for the face pack {face} ({size} bytes)')
        free.remove(fit)
        target = fit[1]
        handle.seek(archive.base + offset)
        (zs2 / f'{target}_{second.names[target]}').write_bytes(handle.read(size))
        values[face] = 13234 + target
    if faces:
        print(f'{len(faces)} face packs of the modified disc moved to placeholder entries (the original face region stays)')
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
    parser.add_argument('--faces', action='store_true', help='the face packs the scripts name (the FCE_*.pak of the modified disc, 2148 to 2438) are copied into unused placeholder entries and the scripts '
                        'point there: the original face region stays, so the face lookups of the game itself stay right (needs --safe-packs)')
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
