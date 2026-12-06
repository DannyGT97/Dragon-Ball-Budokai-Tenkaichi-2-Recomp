"""Writes a mod that adds fighters of a modified disc as new fighters in the game's spare numbers (docs/plans/mods/ROSTER_PLAN.md).

    python tools/mods/add_fighters.py <base.iso> <modified.iso> <mod folder> <name>:<number>=<spare> [...] [--slot <n>[:<n>...]]
        [--same <name> ...] [--helper <number> ...] [--title <text>]

Each `<name>:<number>=<spare>` takes the modified disc's fighter `number`, whose files are named `<name>_...` in its archives'
names tables (e.g. Future_Gohan_0:127=134), into the spare fighter `spare` (130 to 139: files named `Wii_<spare-129>_...`). Every
file of the fighter in ZS2US_2.AFS (costume packs, animations, effects, voice packs and lines, tags) goes to its spare twin of the
same name, as an archive entry of the mod (services/devices/disc_mods.h). Its record of progress_chara_param.dat (16 bytes, entry
2170) goes to the spare's, each costume pack names the spare (part 17, byte 61: its voice lines and more) and its transformation targets (part 17, bytes 0 to 3), with the forms it names (bytes 12 to 15) moved to their spare numbers when they are among the fighters
added. Files of the fighter with no spare twin (the select screen's pictures in ZS2US_1.AFS) are listed, not taken; the select
screen's assets go to roster/<spare>.icon, .name and .img, and each --slot (the modified disc's numbers of the forms it switches
between; a form that is not one of the fighters added keeps its number: the game's own) to roster.txt.
--helper <number>: a placeholder fighter (130 to 133) the modified disc uses as a helper model (a move loads its pack mid-fight): its nine files at
30985 + 9 x number and its two voice packs (30845 and 30705 + number) go to the same entries, whole; its voice lines are not taken (the modified
disc's table gives them sizes of a gigabyte).
--same <name>: a character the modified disc changes and the base disc keeps in its own number (Raditz, Nappa: the DX's moves,
models and voices): every entry of ZS2US_2.AFS named <name>_... goes to the same index, whole.
"""
import argparse
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_afs import Archive  # noqa: E402
from add_costumes import merge_costumes  # noqa: E402
import bpe  # noqa: E402

RECORDS = 2170
DELETED = 98
RECORD_SIZE = 16


def read(archive, handle, index):
    offset, size = archive.entries[index]
    handle.seek(archive.base + offset)
    return handle.read(size)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('base', type=Path)
    parser.add_argument('modified', type=Path)
    parser.add_argument('folder', type=Path)
    parser.add_argument('fighters', nargs='+')
    parser.add_argument('--same', action='append', default=[], help='a character taken whole into its own entries (the same indexes)')
    parser.add_argument('--helper', type=int, action='append', default=[])
    parser.add_argument('--title', default='', help='the mod.txt line')
    parser.add_argument('--slot', action='append', default=[], help='a reserve slot: the numbers on the modified disc of the forms it switches between, a:b')
    args = parser.parse_args()
    moves = []
    for text in args.fighters:
        match = re.fullmatch(r'(\w+):(\d+)=(\d+)', text)
        # A spare 130 to 139, or the number the base disc deleted (98: "Delete Character", no save record of its own) in place.
        if not match or not (130 <= int(match[3]) <= 139 or int(match[2]) == int(match[3]) == DELETED):
            raise SystemExit(f'{text}: expected <name>:<number>=<spare 130..139>, or {DELETED}:{DELETED} in place')
        moves.append((match[1], int(match[2]), int(match[3])))
    renumber = {number: spare for _, number, spare in moves}
    base_handle, modified_handle = open(args.base, 'rb'), open(args.modified, 'rb')
    for path in ('DATA/ZS2US_1.AFS', 'DATA/ZS2US_2.AFS'):
        base, modified = Archive(args.base, path), Archive(args.modified, path)
        if len(base.entries) != len(modified.entries):
            raise SystemExit(f'{path}: the discs have different entry counts')
        by_name = {name: index for index, name in enumerate(modified.names)}
        out = args.folder / path
        for name, number, spare in moves:
            taken, left = 0, []
            for index, entry in enumerate(modified.names):
                if not entry.startswith(name + '_'):
                    continue
                twin = by_name.get(f'Wii_{spare - 129}_' + entry[len(name) + 1:]) if spare != number else index
                # The fighter's nine files at 30985 + 9 x number are found by position: the DX's names table has typos there
                # (Wii_8's animations named Wii_9_anm.pak).
                if spare != number and 30985 + 9 * number <= index < 30985 + 9 * number + 9:
                    twin = 30985 + 9 * spare + index - (30985 + 9 * number)
                if twin is None:
                    left.append(entry)
                    continue
                out.mkdir(parents=True, exist_ok=True)
                data = read(modified, modified_handle, index)
                if re.search(r'_\dp\.pak$', entry):
                    data = renumber_pack(data, number, spare, renumber)
                (out / f'{twin}_{Path(entry).stem}{Path(entry).suffix}').write_bytes(data)
                taken += 1
            print(f'{path}: {name} ({number}) -> {"in place" if spare == number else f"Wii_{spare - 129}"} ({spare}): {taken} files'
                  + (f'; without a spare twin: {", ".join(left)}' if left else ''))
        if path.endswith('ZS2US_2.AFS'):
            for number in args.helper:
                out.mkdir(parents=True, exist_ok=True)
                wanted = list(range(30985 + 9 * number, 30985 + 9 * number + 9)) + [30845 + number, 30705 + number]
                for index in wanted:
                    if modified.entries[index][1] != base.entries[index][1] or read(modified, modified_handle, index) != read(base, base_handle, index):
                        (out / f'{index}_{modified.names[index]}').write_bytes(read(modified, modified_handle, index))
                print(f'{path}: helper fighter {number}: its files from the modified disc')
            for name in args.same:
                taken = 0
                for index, entry in enumerate(modified.names):
                    if entry.startswith(name + '_'):
                        out.mkdir(parents=True, exist_ok=True)
                        (out / f'{index}_{entry}').write_bytes(read(modified, modified_handle, index))
                        taken += 1
                print(f'{path}: {name} taken whole into its own entries: {taken} files')
    # The records.
    records_archive = Archive(args.modified, 'DATA/ZS2US_2.AFS')
    records = read(records_archive, modified_handle, RECORDS)
    lines = ['# Records of progress_chara_param.dat for the added fighters (tools/mods/add_fighters.py).']
    for name, number, spare in moves:
        record = bytearray(records[number * RECORD_SIZE:(number + 1) * RECORD_SIZE])
        for k in range(12, 16):
            if record[k] in renumber:
                record[k] = renumber[record[k]]
        lines.append(f'# {name}: fighter {number} -> {spare}')
        lines.append(f'{spare * RECORD_SIZE} ' + ' '.join(f'{b:02x}' for b in record))
    out = args.folder / 'DATA/ZS2US_2.AFS'
    out.mkdir(parents=True, exist_ok=True)
    (out / f'{RECORDS}_progress_chara_param.patch').write_text('\n'.join(lines) + '\n', encoding='ascii')
    print(f'{RECORDS}_progress_chara_param.patch: {len(moves)} records')
    # The costumes each new fighter offers (runtime/ee/mod_costumes.h: the game offers 2 for any fighter above 130).
    merge_costumes(args.folder / 'costumes.txt', {spare: records[number * RECORD_SIZE + 9] for _, number, spare in moves})
    # The select screen's assets (runtime/ee/reserve_slots.h): each fighter's icon and name from the modified disc's Versus_US.pak
    # (ZS2US_1.AFS 1350, part 0 compressed: its part 0 the icons pack, compressed again; its part 12 the names pack) and its big
    # picture (ZS2US_1.AFS 1387 + number, as on the disc: compressed).
    versus_archive = Archive(args.modified, 'DATA/ZS2US_1.AFS')
    versus = read(versus_archive, modified_handle, 1350)
    inner = bpe.expand(pack_parts(versus)[0])
    inner_parts = pack_parts(inner)
    icons, names = pack_parts(bpe.expand(inner_parts[0])), pack_parts(inner_parts[12])
    roster = args.folder / 'roster'
    roster.mkdir(parents=True, exist_ok=True)
    for name, number, spare in moves:
        (roster / f'{spare}.icon').write_bytes(icons[number])
        (roster / f'{spare}.name').write_bytes(names[number])
        (roster / f'{spare}.img').write_bytes(read(versus_archive, modified_handle, 1387 + number))
        text = names[number][2:].decode('utf-16-le', 'replace').split('\0')[0]
        print(f'roster/{spare}: icon {len(icons[number])} bytes, name "{text}", picture')
    slots = [' '.join(str(renumber.get(int(f), int(f))) for f in slot.split(':')) for slot in args.slot]
    (args.folder / 'roster.txt').write_text(
        '# Reserve slots holding fighters (runtime/ee/reserve_slots.h): "slot" and the forms the slot switches between.\n'
        + ''.join(f'slot {s}\n' for s in slots), encoding='ascii')
    if args.title:
        (args.folder / 'mod.txt').write_text(args.title + '\n', encoding='utf-8')


CHARACTER_PART, CHARACTER_BYTE = 17, 61


def renumber_pack(data, number, spare, renumber):
    """A costume pack names its fighter in part 17, byte 61 (2026-12-06: the same place in every pack compared): the game takes the
    fighter's voice lines (13234 + language base + 100 x that number + line), and more, from it. A pack copied to a spare names the
    spare; a pack naming another fighter is left as it is. Part 17's first four bytes are the fighters it transforms to (Goku's:
    1, 2, 3, 255; read by 0x23F460): those among the fighters added are renumbered too."""
    count = struct.unpack_from('<I', data)[0]
    if count <= CHARACTER_PART:
        return data
    start = struct.unpack_from('<I', data, 4 + 4 * CHARACTER_PART)[0]
    out = bytearray(data)
    at = start + CHARACTER_BYTE
    if at < len(data) and data[at] == number:
        out[at] = spare
    for k in range(4):
        if start + k < len(data) and data[start + k] in renumber:
            out[start + k] = renumber[data[start + k]]
    return bytes(out)


def pack_parts(data):
    count = struct.unpack_from('<I', data)[0]
    offsets = struct.unpack_from('<%dI' % (count + 1), data, 4)
    return [data[offsets[k] & ~3:offsets[k + 1] & ~3] for k in range(count)]


if __name__ == '__main__':
    main()
