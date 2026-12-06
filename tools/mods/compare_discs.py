"""Compares two disc images of the game file by file (ISO9660): which files a mod changed, added or removed, with their
place (first sector) and size on each disc. The mods plan (docs/plans/mods/MODS_PLAN.md) starts from this.

    python tools/mods/compare_discs.py <base.iso> <modified.iso> [--extract <folder>]

--extract writes the changed and added files of the modified disc into <folder>, by their path on the disc: a mod folder
for the port (data/mods/<name>/files/...). Nothing of the game goes into the repository; the folder stays local.
"""
import argparse
import hashlib
from pathlib import Path

SECTOR = 2048


def files(path):
    """{disc path: (first sector, size)} of every file of an ISO9660 image."""
    out = {}
    with open(path, 'rb') as disc:
        def sector(n, count=1):
            disc.seek(n * SECTOR)
            return disc.read(count * SECTOR)
        pvd = sector(16)
        if pvd[:6] != b'\x01CD001':
            raise SystemExit(f'{path}: not an ISO9660 image')
        root = pvd[156:190]

        def walk(extent, size, prefix):
            data = sector(extent, (size + SECTOR - 1) // SECTOR)
            at = 0
            while at < len(data):
                length = data[at]
                if length == 0:
                    at = (at // SECTOR + 1) * SECTOR  # The rest of this sector is padding.
                    continue
                record = data[at:at + length]
                at += length
                lba = int.from_bytes(record[2:6], 'little')
                bytes_ = int.from_bytes(record[10:14], 'little')
                flags = record[25]
                name_length = record[32]
                name = record[33:33 + name_length]
                if name in (b'\x00', b'\x01'):
                    continue
                text = name.decode('ascii', 'replace').split(';')[0]
                if flags & 2:
                    walk(lba, bytes_, prefix + text + '/')
                else:
                    out[prefix + text] = (lba, bytes_)
        walk(int.from_bytes(root[2:6], 'little'), int.from_bytes(root[10:14], 'little'), '')
    return out


def digest(path, lba, size):
    hash_ = hashlib.sha1()
    with open(path, 'rb') as disc:
        disc.seek(lba * SECTOR)
        left = size
        while left:
            chunk = disc.read(min(left, 1 << 22))
            if not chunk:
                break
            hash_.update(chunk)
            left -= len(chunk)
    return hash_.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('base', type=Path)
    parser.add_argument('modified', type=Path)
    parser.add_argument('--extract', type=Path)
    args = parser.parse_args()
    base, modified = files(args.base), files(args.modified)
    changed, added, removed, same = [], [], [], 0
    for name, (lba, size) in sorted(modified.items()):
        if name not in base:
            added.append(name)
        elif base[name][1] != size or digest(args.base, *base[name]) != digest(args.modified, lba, size):
            changed.append(name)
        else:
            same += 1
    removed = sorted(set(base) - set(modified))
    print(f'{len(base)} files on the base disc, {len(modified)} on the modified one: {same} the same, {len(changed)} changed, '
          f'{len(added)} added, {len(removed)} removed')
    for name in changed:
        (bl, bs), (ml, ms) = base[name], modified[name]
        moved = '' if bl == ml else f', moved from sector {bl} to {ml}'
        print(f'  changed {name}: {bs} -> {ms} bytes{moved}')
    for name in added:
        print(f'  added   {name}: {modified[name][1]} bytes at sector {modified[name][0]}')
    for name in removed:
        print(f'  removed {name}')
    if args.extract:
        for name in changed + added:
            lba, size = modified[name]
            target = args.extract / name
            target.parent.mkdir(parents=True, exist_ok=True)
            with open(args.modified, 'rb') as disc:
                disc.seek(lba * SECTOR)
                target.write_bytes(disc.read(size))
        print(f'Extracted {len(changed) + len(added)} files to {args.extract}')


if __name__ == '__main__':
    main()
