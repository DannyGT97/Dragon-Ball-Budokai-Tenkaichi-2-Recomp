"""Builds the BT4-Goku mod: Budokai Tenkaichi 4's Goku and his five transformations as new fighters of BT2 (docs/plans/mods/BT4_STUDY.md).

    python tools/mods/build_bt4_goku_mod.py <bt2.iso> <bt4.iso> <mod folder>

One reserve slot, "Goku (Súper)", switches between six fighters, the spare numbers 134 to 139 (the mod does not run with the DX mod, which uses them):

    134 base (BT4 character 3)   135 Super Saiyan (4)   136 Super Saiyan 2 (5)   137 Super Saiyan 3 (6)   138 Super Saiyan God (59)   139 Super Saiyan God Super Saiyan (122)

Each form is BT2's Goku (his moves, ki, hit data, voices and sounds: nine files, the voice packs and the 200 voice lines, copied to the spare's own entries) with BT4's
model and textures in its costume packs (`bt4_costume.py`: the skeleton is the same data in both games). The forms a fighter transforms to (part 17, bytes 0 to 3, and
the record's bytes 12 to 15) are BT4's lists for the character, renumbered to the spares. The costumes are BT4's set-0 costumes whose model BT2 can hold and the port can draw, cycled to five (every form has the same costume numbers).
The mod is local (data/mods, ignored by git) and holds content from both discs.
"""
import argparse
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from add_costumes import merge_costumes  # noqa: E402
from add_fighters import pack_parts  # noqa: E402
from bt4_character import RECORD_SHIFT, costume_counts, locate, MODEL_BASE, TABLE_START, RECORD_SIZE  # noqa: E402
from bt4_costume import bt4_parts, make_pack  # noqa: E402
from bt4_index import Bt4Disc  # noqa: E402
from build_afs_mod import pack, parts  # noqa: E402
from compare_afs import Archive  # noqa: E402
import bpe  # noqa: E402

FIRST_PACK = 30985
RECORDS = 2170
BT2_RECORD = 16
COSTUMES = 4  # BT4's four selectable costumes per form (the user, 2026-12-07); the rest of a form's packs are its damaged versions
# Packs the port cannot draw (headless fights of 2026-12-07): character -> pack numbers left out.
# The form's four selectable costumes as pack numbers in its run (set 0 then set 1), marked by the user on the contact sheet of 2026-12-07; the rest of the run are
# the damaged versions (struggle damage and the like). Only Super Saiyan (BT4 character 4) is marked so far: the others stay on their first four packs.
SELECTABLE = {4: [0, 5, 9, 10]}
SKIP = {6: {2}}  # BT4 packs left out: character 6's pack 2 stops the port with a bad memory access (the CLUT load controls the others used are supported since 2026-12-07)
# (spare fighter, BT2 fighter whose moves it uses, BT4 character)
# The god forms use the Super Saiyan Goku's files (BT2's Super Saiyan 3 brings sparks that do not belong to them; the base has no revert).
FORMS = [(134, 0, 3), (135, 1, 4), (136, 2, 5), (137, 3, 6), (138, 1, 59), (139, 1, 122)]
BASE = 134
NONE = 255
NAME = 'Goku (Súper)'


def read(archive, handle, index):
    offset, size = archive.entries[index]
    handle.seek(archive.base + offset)
    return handle.read(size)


def bt4_forms(disc, character):
    """The four forms BT4's record lists for a character (text numbering), 255 = none."""
    data = disc.read(1, 8)
    at = TABLE_START + RECORD_SIZE * character + 44  # its own record (the models' blocks are one record on: see bt4_character.RECORD_SHIFT)
    return list(data[at:at + 4])


def convertible_costumes(disc, counts, character):
    """The form's four selectable costumes, by costume number 0 to 3: the first four packs of its block read as one run (set 0 then set 1: the
    user, 2026-12-07, "four costumes, the damaged ones are outside them"; the first four packs of Super Saiyan and of Super Saiyan God Super
    Saiyan carry the same body textures). A pack whose model BT2's header cannot hold, or that the port cannot draw, is left out (the form's
    first stands in for it). Returns [(number, pack parts)]."""
    block = character + RECORD_SHIFT
    first = MODEL_BASE + 2 * sum(counts[:block])
    out = []
    for slot, number in enumerate(SELECTABLE.get(character, range(min(COSTUMES, 2 * counts[block])))):
        if number in SKIP.get(character, ()):
            continue
        theirs = bt4_parts(disc.read(*locate(first + number)))
        model = theirs[2]
        if model[0x4D] or model[0x4E] or model[0x52] or model[0x53]:
            continue  # an extended header: a BT4-only feature
        try:
            make_pack([bytes(0x60)] * 52, theirs, 'bt4')  # whether its textures convert
        except SystemExit:
            continue
        out.append((slot, theirs))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('bt2', type=Path)
    parser.add_argument('bt4', type=Path)
    parser.add_argument('folder', type=Path)
    args = parser.parse_args()
    archive, versus_archive = Archive(args.bt2, 'DATA/ZS2US_2.AFS'), Archive(args.bt2, 'DATA/ZS2US_1.AFS')
    handle = open(args.bt2, 'rb')
    other = Bt4Disc(args.bt4)
    counts = costume_counts(other)
    spares = {character: spare for spare, _, character in FORMS}
    out = args.folder / 'DATA/ZS2US_2.AFS'
    out.mkdir(parents=True, exist_ok=True)
    records = read(archive, handle, RECORDS)
    patch = ['# Records of progress_chara_param.dat for the Goku (Súper) forms (tools/mods/build_bt4_goku_mod.py).']
    cost = {}
    for spare, source, character in FORMS:
        # Part 17 (BT2's Goku: base 01 02 03 ff, Super Saiyan ff 02 03 00, with the costs 1 2 3 1 / 1 1 2 0): four slots. The fighter's move scripts try
        # slot 0 for R3 alone and slots 1 and 2 for the directional pad with R3 (as in BT2), and slot 3 is the way back to the base (cost 0).
        # Here a form's slots 0 to 2 are the next three forms of the chain (so R3 always goes to the next one and the pad jumps further) and slot 3 the base.
        level = [s for s, _, _ in FORMS].index(spare)
        ahead = [s for s, _, _ in FORMS][level + 1:level + 4]
        targets = ahead + [NONE] * (3 - len(ahead)) + [BASE if spare != BASE else NONE]
        costs = [k + 1 for k in range(len(ahead))] + [1] * (3 - len(ahead)) + [0 if spare != BASE else 1]
        forms = [s for s, _, _ in FORMS if s != spare][:4]
        choices = convertible_costumes(other, counts, character)
        if not choices:
            raise SystemExit(f'BT4 character {character}: no costume BT2 can hold')
        own_pack = read(archive, handle, FIRST_PACK + 9 * source)
        own, first = parts(own_pack)
        by_costume = dict(choices)
        for k in range(COSTUMES):
            # Costume k is BT4's costume k (so the same outfit is worn through the transformations); one BT4 lacks or the port cannot draw is the form's first.
            theirs = by_costume.get(k, choices[0][1])
            merged = make_pack(own, theirs, 'bt4')
            p17 = bytearray(merged[17])
            if p17[61] == source:
                p17[61] = spare
            p17[0:4] = bytes(targets)
            p17[4:8] = bytes(costs)
            # Byte 8 is the slot R3 alone takes (read at 0x23DD54: the directional pad picks slots 0 to 3 for buttons 14, 15, 13 and 8, and with none the signed byte at 8 is
            # the slot; BT2's Goku has 0, 1, 2, ff for the base and the three Super Saiyans: the form's own level, so each R3 goes up one). Here always the next form.
            p17[8] = 0 if ahead else 0xFF
            merged[17] = bytes(p17)
            (out / f'{FIRST_PACK + 9 * spare + k}_BT4_Goku_{spare}_{k + 1}p.pak').write_bytes(pack(merged, first))
        for k in range(6, 9):  # animations, effects, move scripts: BT2's Goku's, as they are
            data = read(archive, handle, FIRST_PACK + 9 * source + k)
            (out / f'{FIRST_PACK + 9 * spare + k}_BT4_Goku_{spare}_{("anm", "eff", "anm_gsc")[k - 6]}.pak').write_bytes(data)
        for base in (30705, 30845):  # the voice packs (Japanese, English)
            (out / f'{base + spare}_BT4_Goku_{spare}_Voice.pak').write_bytes(read(archive, handle, base + source))
        for base, lang in ((2705, 'JP'), (16705, 'US')):  # the 100 voice lines
            for line in range(100):
                (out / f'{base + 100 * (spare - 134) + 13400 + line}_BT4_Goku_{spare}_{500 + line}_{lang}.adx').write_bytes(
                    read(archive, handle, base + 100 * source + line))
        record = bytearray(records[source * BT2_RECORD:(source + 1) * BT2_RECORD])
        record[9] = COSTUMES
        record[12:16] = bytes(forms)
        patch.append(f'# BT4 character {character} on BT2 fighter {source} -> {spare}: forms {forms}')
        patch.append(f'{spare * BT2_RECORD} ' + ' '.join(f'{b:02x}' for b in record))
        cost[spare] = COSTUMES
        print(f'{spare}: BT4 character {character} (costumes used {[k for k, _ in choices]}), BT2 fighter {source}, forms {forms}')
    (out / f'{RECORDS}_progress_chara_param.patch').write_text('\n'.join(patch) + '\n', encoding='utf-8')
    merge_costumes(args.folder / 'costumes.txt', cost)
    # The select screen: BT2's Goku's icon and big picture, the name "Goku (Super)" for every form.
    versus = read(versus_archive, handle, 1350)
    inner = pack_parts(bpe.expand(pack_parts(versus)[0]))
    icons, names = pack_parts(bpe.expand(inner[0])), pack_parts(inner[12])
    roster = args.folder / 'roster'
    roster.mkdir(parents=True, exist_ok=True)
    name_bytes = b'\xff\xfe' + NAME.encode('utf-16-le')
    name_bytes += bytes(len(names[0]) - len(name_bytes))
    for spare, source, _ in FORMS:
        (roster / f'{spare}.icon').write_bytes(icons[source])
        (roster / f'{spare}.name').write_bytes(name_bytes)
        (roster / f'{spare}.img').write_bytes(read(versus_archive, handle, 1387 + source))
    (args.folder / 'roster.txt').write_text(
        '# Reserve slots holding fighters (runtime/ee/reserve_slots.h): "slot" and the forms the slot switches between.\n'
        + 'slot ' + ' '.join(str(s) for s, _, _ in FORMS) + '\n', encoding='ascii')
    (args.folder / 'mod.txt').write_text(
        'Goku (Súper): Budokai Tenkaichi 4\'s Goku and his transformations (Super Saiyan, 2, 3, God, God Super Saiyan) as new fighters, with BT2\'s Goku\'s moves. Uses fighters 134 to 139: not with the DX mod.\n',
        encoding='utf-8')
    print(f'mod written to {args.folder}')


if __name__ == '__main__':
    main()
