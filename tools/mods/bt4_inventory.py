"""Read-only inventory of a Budokai Tenkaichi 4 modded disc (the BT4-Mod study, docs/plans/mods/BT4_STUDY.md).

    python tools/mods/bt4_inventory.py <bt4.iso> [--out work/bt4/inventory.txt]

Lists the disc's files, and for each AFS archive its entry count, the sizes and the names it holds, and groups entries by the
name's pattern (the characters' files). Numbers and names only: nothing of the disc is copied.
"""
import argparse
import collections
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_afs import Archive  # noqa: E402
from compare_discs import SECTOR, files  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('iso', type=Path)
    parser.add_argument('--out', type=Path, default=Path('work/bt4/inventory.txt'))
    args = parser.parse_args()
    listing = files(args.iso)
    lines = [f'{len(listing)} files on {args.iso.name}']
    for path, (lba, size) in sorted(listing.items(), key=lambda item: item[1][0]):
        lines.append(f'  {path}: sector {lba}, {size} bytes')
    with open(args.iso, 'rb') as disc:
        for path, (lba, size) in sorted(listing.items()):
            disc.seek(lba * SECTOR)
            head = disc.read(32)
            if head[:4] != b'AFS\x00':
                if path.endswith('.AFS') or path.endswith('.DIR'):
                    lines.append(f'\n{path}: not an AFS (BT2) container; first 32 bytes {head.hex(" ")}')
                continue
            archive = Archive(args.iso, path)
            lines.append(f'\n{path}: {len(archive.entries)} entries')
            groups = collections.Counter(re.sub(r'\d+', '#', name) for name in archive.names)
            for pattern, count in groups.most_common(40):
                lines.append(f'  {count:6d}  {pattern}')
            sample = [f'{i}:{archive.names[i]}({archive.entries[i][1]})' for i in range(0, len(archive.entries), max(1, len(archive.entries) // 40))]
            lines.append('  sample: ' + ' '.join(sample))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text('\n'.join(lines), encoding='utf-8')
    print('\n'.join(lines[:60]))
    print(f'... full inventory in {args.out}')


if __name__ == '__main__':
    main()
