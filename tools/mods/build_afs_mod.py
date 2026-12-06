"""Builds a mod's AFS archive: the base disc's archive with chosen entries taken from a modified disc (docs/plans/mods/DX_MOD_PLAN.md).

    python tools/mods/build_afs_mod.py <base.iso> <modified.iso> <disc path of the AFS> <mod folder> --take <regex> [--take ...]
           [--skins]

--take: entries whose name (the modified disc's names table) matches are taken whole from the modified disc.
--skins: in each costume pack (<character>_<n>p.pak) of the same character on both discs (the first three moves of its English
    move list in common) with the same skeleton (part 1), the parts 0 to 11 (model, textures, faces) are taken from the modified
    disc; everything else stays the base disc's.
The archive is written to <mod folder>/<disc path>, laid out as the base's (entries 2048-aligned, the names table last).
"""
import argparse
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_afs import Archive  # noqa: E402

ALIGN = 2048
SKIN_PARTS = range(0, 12)


def read(archive, handle, index):
    offset, size = archive.entries[index]
    handle.seek(archive.base + offset)
    return handle.read(size)


def parts(pack):
    count = struct.unpack('<I', pack[:4])[0]
    offsets = list(struct.unpack('<%dI' % (count + 1), pack[4:8 + 4 * count]))
    return [pack[offsets[k]:offsets[k + 1]] for k in range(count)], offsets[0]


def pack(items, first):
    """A pack with `items`, laid out as the game's: the count, the offsets (count + 1), the parts from `first` on, each 16-aligned."""
    header = 4 + 4 * (len(items) + 1)
    at = max(first, header)
    offsets, body = [], bytearray()
    for item in items:
        offsets.append(at + len(body))
        body += item
        body += b'\0' * (-len(body) % 16)
    offsets.append(at + len(body))
    out = bytearray(struct.pack('<I', len(items)) + struct.pack('<%dI' % len(offsets), *offsets))
    out += b'\0' * (at - len(out))
    return bytes(out + body)


def moves(part):
    if not part:
        return []
    text = part[2:].decode('utf-16-le', 'replace')
    return [m.strip() for m in re.findall(r'%0([^\n%#&$]+)', text)[:3]]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('base', type=Path)
    parser.add_argument('modified', type=Path)
    parser.add_argument('path')
    parser.add_argument('folder', type=Path)
    parser.add_argument('--take', action='append', default=[])
    parser.add_argument('--skins', action='store_true')
    args = parser.parse_args()
    base, mod = Archive(args.base, args.path), Archive(args.modified, args.path)
    if len(base.entries) != len(mod.entries):
        raise SystemExit('The archives have different entry counts: entries would move (not supported)')
    takes = [re.compile(t) for t in args.take]
    target = args.folder / args.path
    target.parent.mkdir(parents=True, exist_ok=True)
    taken = skinned = kept_other = 0
    count = len(base.entries)
    with open(args.base, 'rb') as hb, open(args.modified, 'rb') as hm, open(target, 'wb') as out:
        first = base.entries[0][0]
        out.write(b'\0' * first)
        table = []
        for index in range(count):
            name = mod.names[index]
            data = None
            if any(t.search(name) for t in takes):
                data = read(mod, hm, index)
                taken += 1
            elif args.skins and re.match(r'.+_\dp\.pak$', name):
                original, changed = read(base, hb, index), read(mod, hm, index)
                if original != changed:
                    a_parts, a_first = parts(original)
                    b_parts, _ = parts(changed)
                    same_character = len(a_parts) > 47 and len(b_parts) > 47 and any(
                        x == y for x, y in zip(moves(a_parts[47]), moves(b_parts[47])))
                    same_skeleton = len(a_parts) > 1 and len(b_parts) > 1 and a_parts[1] == b_parts[1]
                    if same_character and same_skeleton and len(a_parts) == len(b_parts):
                        merged = [b_parts[k] if k in SKIN_PARTS else a_parts[k] for k in range(len(a_parts))]
                        if merged != a_parts:
                            data = pack(merged, a_first)
                            skinned += 1
                    else:
                        kept_other += 1
            if data is None:
                data = read(base, hb, index)
            position = out.tell()
            out.write(data)
            out.write(b'\0' * (-out.tell() % ALIGN))
            table.append((position, len(data)))
        # The names table: the base's, after the entries.
        names_at = out.tell()
        hb.seek(base.base + 8 + 8 * count)
        base_names_at, base_names_size = struct.unpack('<II', hb.read(8))
        names = b''
        if base_names_at:
            hb.seek(base.base + base_names_at)
            names = hb.read(base_names_size)
            out.write(names)
            out.write(b'\0' * (-out.tell() % ALIGN))
        out.seek(0)
        out.write(b'AFS\0' + struct.pack('<I', count))
        for position, size in table:
            out.write(struct.pack('<II', position, size))
        out.write(struct.pack('<II', names_at if names else 0, len(names)))
        # Some readers look for the names table's place just before the first entry.
        out.seek(first - 8)
        out.write(struct.pack('<II', names_at if names else 0, len(names)))
    print(f'{target}: {count} entries; {taken} taken whole, {skinned} costume packs with the modified skin, '
          f'{kept_other} costume packs kept (another character or skeleton)')


if __name__ == '__main__':
    main()
