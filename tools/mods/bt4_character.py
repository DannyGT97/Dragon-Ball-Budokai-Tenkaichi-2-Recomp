"""Lists where one character's files are on the Budokai Tenkaichi 4 modded disc (docs/plans/mods/BT4_STUDY.md, "How a character's files are found").

    python tools/mods/bt4_character.py <bt4.iso> <character> [--extract <folder>]

The places come from the game's own code (the loader around 0x127340 and the helpers at 0x26bdfc, 0x26bd98, 0x19bdc4, 0x19be04, 0x19bd88 of
SLUS_219.78), not from guessing:

* a global file id maps to an archive and an index: id <= 0 or id >= 0x10CC0 -> archive 0, index id - 0x10CC0; 1 <= id < 0xD48 -> archive 1, index id - 1;
  0xD48 <= id < 0x10CC0 -> archive 2, index id - 0xD48 (archive 3 is read by streaming calls, not by id);
* sound bank of costume k: id 0x590 + 10 * character + k (archive 1);
* model packs: id 0x1612 + 2 * (sum of the costume counts N of the characters before) + k, and the second set N further on (archive 2);
  N is the u16 at +40 of 60-byte record `character` of the table at offset 0x20 of archive 1 entry 8 (the forms are the four bytes at +44);
* voice bank: id 0x1D012 + character (or 0x1D10C + character with the save's voice flag) (archive 0);
* skill text: archive 2 entry 1005 + character (read by the roster screens, found by its text, not by the loader).

--extract writes the files under <folder> (work/, ignored by git). Nothing of the disc goes into the repository.
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bt4_index import Bt4Disc  # noqa: E402

MODEL_BASE = 0x1612
SOUND_BASE = 0x590
VOICE_BASE = 0x1D012
VOICE_BASE_FLAG = 0x1D10C
RECORD_TABLE = (1, 8)  # archive 1, entry 8: records of 60 bytes from offset 0x20 (the first part's start: the code adds the pak's first offset)
TABLE_START = 0x20
RECORD_SHIFT = 1  # a character's packs are those of the table's record character + 1 (seen: record 59 renders the Supreme Kai, the text of character 58 is his; 4 is the base Goku)
RECORD_SIZE = 60
RECORD_COUNT = 250


def locate(file_id):
    """(archive, index) of a global file id."""
    if file_id <= 0 or file_id >= 0x10CC0:
        return 0, file_id - 0x10CC0
    if file_id < 0xD48:
        return 1, file_id - 1
    return 2, file_id - 0xD48


def costume_counts(disc):
    data = disc.read(*RECORD_TABLE)
    return [struct.unpack_from('<H', data, TABLE_START + RECORD_SIZE * n + 40)[0] for n in range(RECORD_COUNT)]


def character_files(disc, character):
    counts = costume_counts(disc)
    block = character + RECORD_SHIFT
    count = counts[block]
    first = MODEL_BASE + 2 * sum(counts[:block])
    out = {'costumes': count, 'record': TABLE_START + RECORD_SIZE * character}
    out['sound banks'] = [locate(SOUND_BASE + 10 * character + k) for k in range(10)]
    out['models (set 0)'] = [locate(first + k) for k in range(count)]
    out['models (set 1)'] = [locate(first + count + k) for k in range(count)]
    out['voice bank'] = [locate(VOICE_BASE + character), locate(VOICE_BASE_FLAG + character)]
    out['skill text'] = [(2, 1005 + character)]
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('iso', type=Path)
    parser.add_argument('character', type=int)
    parser.add_argument('--extract', type=Path)
    args = parser.parse_args()
    disc = Bt4Disc(args.iso)
    for group, places in character_files(disc, args.character).items():
        if not isinstance(places, list):
            print(f'{group}: {places}')
            continue
        print(f'{group}:')
        for archive, index in places:
            entry = disc.entry(archive, index)
            print(f'  archive {archive} entry {index}: {entry[1] // 2048} sectors')
            if args.extract and entry[1]:
                target = args.extract / f'c{args.character}' / f'{group.replace(" ", "_")}_{archive}_{index}.bin'
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(disc.read(archive, index))


if __name__ == '__main__':
    main()
