"""The file index of the Budokai Tenkaichi 4 modded disc (docs/plans/mods/BT4_STUDY.md, "The file index").

The archives PZS4US0..3.AFS carry no table of their own: `BIN/DBZ4.BIN` holds one section per archive,

    +0x00  u32 0, u32 section size - 8, u32 file count, u32 file count (a section is 0x120 + 2 x count bytes, up to 16)
    +0x10  the archive's name (zero padded to 0x110)
    +0x110 u16 x count: each file's size in 2048-byte sectors (0 = absent), the files one after another from the archive's start

Library and command line (read-only; `extract` writes one file under work/, which stays out of git):

    python tools/mods/bt4_index.py <bt4.iso> summary
    python tools/mods/bt4_index.py <bt4.iso> list <archive 0-3> [first] [last]
    python tools/mods/bt4_index.py <bt4.iso> extract <archive 0-3> <index> [out]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_discs import SECTOR, files  # noqa: E402

ARCHIVES = ['DATA/PZS4US0.AFS', 'DATA/PZS4US1.AFS', 'DATA/PZS4US2.AFS', 'DATA/PZS4US3.AFS']
NAME_END = 0x110


class Bt4Disc:
    def __init__(self, iso):
        self.iso = Path(iso)
        self.listing = files(self.iso)
        self.archives = self._index()

    def _index(self):
        lba, size = self.listing['BIN/DBZ4.BIN']
        with open(self.iso, 'rb') as disc:
            disc.seek(lba * SECTOR)
            data = disc.read(size)
        out = []
        at = 0
        for path in ARCHIVES:
            used, count, again = struct.unpack_from('<3I', data, at + 4)
            if count != again or not data[at + 16:at + 16 + 11].lower().startswith(b'pzs4us'):
                raise SystemExit(f'DBZ4.BIN: no section for {path} at {at:#x}')
            sizes = struct.unpack_from(f'<{count}H', data, at + NAME_END)
            start = self.listing[path][0] * SECTOR
            entries = []
            position = 0
            for sectors in sizes:
                entries.append((start + position * SECTOR, sectors * SECTOR))
                position += sectors
            out.append(entries)
            at += (NAME_END + 0x10 + count * 2 + 15) & ~15  # the table, 0x10 spare bytes, up to 16 bytes
        return out

    def entry(self, archive, index):
        return self.archives[archive][index]

    def read(self, archive, index, length=None):
        offset, size = self.entry(archive, index)
        with open(self.iso, 'rb') as disc:
            disc.seek(offset)
            return disc.read(size if length is None else min(length, size))


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    disc = Bt4Disc(sys.argv[1])
    command = sys.argv[2]
    if command == 'summary':
        for number, entries in enumerate(disc.archives):
            present = sum(1 for _, size in entries if size)
            print(f'{ARCHIVES[number]}: {len(entries)} entries, {present} present, {sum(size for _, size in entries) // SECTOR} sectors of '
                  f'{disc.listing[ARCHIVES[number]][1] // SECTOR} in the file')
    elif command == 'list':
        number = int(sys.argv[3])
        first = int(sys.argv[4]) if len(sys.argv) > 4 else 0
        last = int(sys.argv[5]) if len(sys.argv) > 5 else min(len(disc.archives[number]) - 1, first + 99)
        for index in range(first, last + 1):
            offset, size = disc.entry(number, index)
            print(f'{index}\t{size // SECTOR} sectors\t{disc.read(number, index, 16).hex(" ") if size else ""}')
    elif command == 'extract':
        number, index = int(sys.argv[3]), int(sys.argv[4])
        out = Path(sys.argv[5]) if len(sys.argv) > 5 else Path(f'work/bt4/extract/{number}_{index:05d}.bin')
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(disc.read(number, index))
        print(out)
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main()
