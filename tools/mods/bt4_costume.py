"""Experiment: a BT2 costume pack carrying a Budokai Tenkaichi 4 character's model (docs/plans/mods/BT4_STUDY.md).

    python tools/mods/bt4_costume.py <bt2.iso> <bt4.iso> <bt2 fighter> <bt2 costume> <bt4 character> <bt4 set 0|1> <bt4 costume> <mod folder> [--header bt4|bt2]

Writes <mod folder>/DATA/ZS2US_2.AFS/<index>_bt4.pak: the BT2 fighter's costume pack (entry 30985 + 9 x fighter + costume) with its skin parts
(0 to 11, as `add_costumes.py` takes them) from the BT4 character's pack where the two games' parts correspond:

    part 1 (skeleton): the same data in both games, kept;      part 2 (the model): BT4's body behind a BT2-style 0x50-byte header;
    parts 3 and 4 (texture paks): BT4's parts 11 and 25;        part 5: BT4's part 12;        parts 6 to 11: BT4's parts 3 to 8, in order.

The correspondences of parts 3 to 11 and the header's counts are hypotheses (the study's first comparison): a part BT4 leaves empty keeps BT2's own.
The mod is for a test run (`BT2_MODS=<folder>`, `BT2_START_BATTLE=<fighter>:<costume>,...`), never for a player's game, and stays under data/mods (ignored by git).
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_afs_mod import pack, parts  # noqa: E402
from bt4_character import costume_counts, locate, MODEL_BASE, RECORD_SHIFT  # noqa: E402
from bt4_index import Bt4Disc  # noqa: E402
from compare_afs import Archive  # noqa: E402

SLOT_BLOCK = Path(__file__).resolve().parents[2].joinpath('work/bt4/slot_block.bin').read_bytes() if Path(__file__).resolve().parents[2].joinpath('work/bt4/slot_block.bin').exists() else bytes([0xFF]) * 0xC0
FIRST_PACK = 30985
BT2_HEADER = 0x50
BT4_HEADER = 0x90


def bt4_parts(data):
    """The parts of a BT4 pack: a count, then that many offsets; a part ends where the next begins."""
    count = struct.unpack_from('<I', data)[0]
    offsets = list(struct.unpack_from(f'<{count}I', data, 4)) + [len(data)]
    return [data[offsets[k]:offsets[k + 1]] for k in range(count)]


def convert_textures(texture_pak):
    """A BT4 texture pak in BT2's layout.

    Both: a 0x20-byte header (row count, 8, a size word, the number of pictures b), the rows of 0x40 bytes (offsets and ends in 4-byte words),
    then the data. BT2 has b picture rows, then b rows that stand for b 0xC0-byte scratch blocks (one per picture, 0xFF-filled in the file,
    word 9 = the picture's number), then the palette rows; BT4 has the pictures and the palettes only. The scratch rows are made and their
    blocks put between the pictures' data and the palettes'.
    """
    count, _, size_word, pictures = struct.unpack_from('<4I', texture_pak)
    if pictures >= count or pictures > 0xFF:
        raise SystemExit(f'a texture pak with an unusual header (word 3 = {pictures:#x}, {count} rows): not converted')
    palettes = count - pictures
    rows = [bytearray(texture_pak[0x20 + 0x40 * k:0x60 + 0x40 * k]) for k in range(count)]
    for row in rows[:pictures]:
        struct.pack_into('<I', row, 0x2C, 0)  # word 11: BT4's own number, 0 in BT2's
    first_palette = struct.unpack_from('<I', rows[pictures])[0] * 4
    shift = 0x40 * pictures  # the rows added push the data down
    block = 0xC0
    for row in rows[:pictures]:
        struct.pack_into('<2I', row, 0, *(v + shift // 4 for v in struct.unpack_from('<2I', row)))
    pictures_end = first_palette + shift
    slots = []
    for n in range(pictures):
        row = bytearray(0x40)
        struct.pack_into('<4I', row, 0, 0, (pictures_end + block * n) // 4, 0, 0xC0)
        struct.pack_into('<2I', row, 0x14, 1, 0)
        struct.pack_into('<I', row, 0x24, n)
        slots.append(row)
    for row in rows[pictures:]:
        struct.pack_into('<I', row, 0, struct.unpack_from('<I', row)[0] + (shift + block * pictures) // 4)
    out_count = 2 * pictures + palettes
    head = struct.pack('<4I', out_count, 8, size_word, 2 * pictures) + bytes(0x10)
    table_end = 0x20 + 0x40 * count
    return (head + b''.join(rows[:pictures]) + b''.join(slots) + b''.join(rows[pictures:])
            + texture_pak[table_end:first_palette] + SLOT_BLOCK * pictures + texture_pak[first_palette:]), pictures


def convert_model(bt4_model, bt2_model, header_from):
    """BT4's records (from 0x90) behind a BT2-style header of 0x50 bytes."""
    if bt4_model[0x4D] or bt4_model[0x4E] or bt4_model[0x52] or bt4_model[0x53]:
        raise SystemExit('this BT4 model has an extended header (bytes 0x4D, 0x4E, 0x52, 0x53 set: a BT4-only feature BT2 has no place for); not converted')
    head = bytearray(bt2_model[:BT2_HEADER])
    body = bt4_model[BT4_HEADER:]
    count = bt4_model[8]
    head[0x10:0x20] = bt4_model[0x18:0x28]  # the four floats
    head[0x20] = count
    if header_from == 'copy':
        a, b, c, d = bt4_model[0x4C], bt4_model[0x4F], bt4_model[0x50], bt4_model[0x51]
        head[0x22] = a
        head[0x25], head[0x26], head[0x27] = b, c, d
        head[0x2A], head[0x2B] = b, c
    if header_from == 'bt4':
        a, b, d = bt4_model[0x4C], bt4_model[0x4F], bt4_model[0x51]  # b = the number of pictures of the texture pak
        head[0x22] = a
        head[0x25], head[0x26], head[0x27] = b, 2 * b, d
        head[0x2A], head[0x2B] = b, 2 * b
    return bytes(head) + body


def make_pack(own, theirs, header='bt4', taken=(2, 3, 4, 5, 6, 7, 8, 9, 10, 11)):
    """The BT2 costume pack `own` (its parts) with the skin parts that correspond to the BT4 pack `theirs` (its parts) in place."""
    merged = list(own)
    if 2 in taken:
        merged[2] = convert_model(theirs[2], own[2], header)
    mapping = {3: 11, 4: 25, 5: 12, 6: 3, 7: 4, 8: 5, 9: 6, 10: 7, 11: 8}
    for mine, their in mapping.items():
        source = theirs[their] if len(theirs) > their else b''
        if mine == 4 and not source:
            source = theirs[11]  # a BT4 pack without a second texture pak: the first one serves for both
        if mine in taken and source:
            merged[mine] = convert_textures(source)[0] if mine in (3, 4) else source
    return merged


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('bt2', type=Path)
    parser.add_argument('bt4', type=Path)
    parser.add_argument('fighter', type=int)
    parser.add_argument('costume', type=int)
    parser.add_argument('character', type=int)
    parser.add_argument('model_set', type=int)
    parser.add_argument('model_costume', type=int)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--header', choices=('bt4', 'copy', 'bt2'), default='bt4')
    parser.add_argument('--parts', default='2,3,4,5,6,7,8,9,10,11', help='the BT2 parts taken from BT4 (a bisection aid)')
    args = parser.parse_args()
    archive = Archive(args.bt2, 'DATA/ZS2US_2.AFS')
    index = FIRST_PACK + 9 * args.fighter + args.costume
    with open(args.bt2, 'rb') as disc:
        offset, size = archive.entries[index]
        disc.seek(archive.base + offset)
        own, first = parts(disc.read(size))
    other = Bt4Disc(args.bt4)
    counts = costume_counts(other)
    block = args.character + RECORD_SHIFT
    start = MODEL_BASE + 2 * sum(counts[:block]) + (counts[block] if args.model_set else 0) + args.model_costume
    theirs = bt4_parts(other.read(*locate(start)))
    taken = {int(x) for x in args.parts.split(',') if x}
    merged = make_pack(own, theirs, args.header, taken)
    out = args.folder / 'DATA/ZS2US_2.AFS'
    out.mkdir(parents=True, exist_ok=True)
    target = out / f'{index}_bt4.pak'
    target.write_bytes(pack(merged, first))
    print(f'{target}: BT2 pack {index} with BT4 character {args.character} set {args.model_set} costume {args.model_costume} (entry {locate(start)[1]} of archive 2)')


if __name__ == '__main__':
    main()
