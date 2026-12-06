"""Compares the AFS archives of two discs entry by entry: which entries a mod changed, by index and name, and how (size), so a
mod can be cut down to some of them (docs/plans/mods/MODS_PLAN.md).

    python tools/mods/compare_afs.py <base.iso> <modified.iso> <disc path of the AFS> [--csv <file>]

An AFS archive: "AFS\\0", the count, then (offset, size) per entry, then (offset, size) of the names table: 48 bytes per entry, its
name in the first 32.
"""
import argparse
import csv
import hashlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_discs import files, SECTOR  # noqa: E402


class Archive:
    def __init__(self, iso, path):
        self.iso = iso
        self.base = files(iso)[path][0] * SECTOR
        with open(iso, 'rb') as disc:
            disc.seek(self.base)
            head = disc.read(8)
            if head[:4] != b'AFS\x00':
                raise SystemExit(f'{path} on {iso}: not an AFS archive')
            count = struct.unpack('<I', head[4:])[0]
            table = disc.read(8 * (count + 1))
            self.entries = [struct.unpack('<II', table[i * 8:i * 8 + 8]) for i in range(count)]
            names_at, names_size = struct.unpack('<II', table[count * 8:count * 8 + 8])
            self.names = [''] * count
            if names_at and names_size >= 48 * count:
                disc.seek(self.base + names_at)
                raw = disc.read(48 * count)
                self.names = [raw[i * 48:i * 48 + 32].split(b'\0')[0].decode('ascii', 'replace') for i in range(count)]

    def digest(self, index):
        offset, size = self.entries[index]
        with open(self.iso, 'rb') as disc:
            disc.seek(self.base + offset)
            return hashlib.sha1(disc.read(size)).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('base', type=Path)
    parser.add_argument('modified', type=Path)
    parser.add_argument('path')
    parser.add_argument('--csv', type=Path)
    args = parser.parse_args()
    a, b = Archive(args.base, args.path), Archive(args.modified, args.path)
    rows = []
    for index in range(max(len(a.entries), len(b.entries))):
        name_a = a.names[index] if index < len(a.entries) else ''
        name_b = b.names[index] if index < len(b.entries) else ''
        size_a = a.entries[index][1] if index < len(a.entries) else None
        size_b = b.entries[index][1] if index < len(b.entries) else None
        if size_a is None:
            state = 'added'
        elif size_b is None:
            state = 'removed'
        elif size_a == size_b and a.digest(index) == b.digest(index):
            state = 'same'
        else:
            state = 'changed'
        rows.append((index, name_a, name_b, size_a, size_b, state))
    counts = {}
    for row in rows:
        counts[row[5]] = counts.get(row[5], 0) + 1
    renamed = sum(1 for r in rows if r[1] and r[2] and r[1] != r[2])
    print(f'{args.path}: {len(a.entries)} entries -> {len(b.entries)}; {counts}; renamed {renamed}')
    if args.csv:
        with open(args.csv, 'w', newline='', encoding='utf-8') as out:
            writer = csv.writer(out)
            writer.writerow(['index', 'base_name', 'modified_name', 'base_size', 'modified_size', 'state'])
            writer.writerows(rows)


if __name__ == '__main__':
    main()
