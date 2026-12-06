"""Tests of the DX mod's tools that need no disc: costumes.txt merging, packs, the character number of a costume pack."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from add_costumes import merge_costumes  # noqa: E402
from add_fighters import renumber_pack  # noqa: E402
from build_afs_mod import pack, parts  # noqa: E402
from diff_adventure import opcodes, safe_sections, safe_values  # noqa: E402


class CostumesFile(unittest.TestCase):
    def test_merge_keeps_other_tools_lines_and_replaces_a_fighters(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'costumes.txt'
            merge_costumes(path, {136: 6, 4: 6})
            merge_costumes(path, {4: 5, 20: 3})
            lines = [line for line in path.read_text().splitlines() if not line.startswith('#')]
            self.assertEqual(lines, ['4 5', '20 3', '136 6'])


class Packs(unittest.TestCase):
    def test_pack_round_trip_keeps_parts_and_first_offset(self):
        items = [bytes([k]) * (k * 7 % 33) for k in range(1, 20)]
        again, first = parts(pack(items, 1024))
        self.assertEqual(first, 1024)
        self.assertEqual([p.rstrip(b'\0') for p in again], [p.rstrip(b'\0') for p in items])

    def test_costume_pack_names_its_spare_fighter_and_its_targets(self):
        # Part 17: bytes 0 to 3 the fighters it transforms to, byte 61 its character number.
        items = [b''] * 17 + [bytes([121, 0, 0, 255]) + bytes(57) + bytes([108]) + bytes(10)]
        data = pack(items, 1024)
        out = renumber_pack(data, 108, 137, {108: 137, 121: 138})
        part = parts(out)[0][17]
        self.assertEqual(list(part[:4]), [138, 0, 0, 255])
        self.assertEqual(part[61], 137)
        self.assertEqual(len(out), len(data))

    def test_another_fighters_pack_is_left_alone(self):
        items = [b''] * 17 + [bytes([255] * 4) + bytes(57) + bytes([50]) + bytes(10)]
        data = pack(items, 1024)
        self.assertEqual(renumber_pack(data, 108, 137, {108: 137}), data)


class AdventureDiff(unittest.TestCase):
    def test_reads_gscf_sections_values_and_opcodes(self):
        # Header plus GSHD, GSCD with a single GSAC command, and GSDT.
        def section(tag, body, number=0):
            return tag + struct.pack('<3I', 16, len(body), number) + body
        gsac = section(b'GSAC', struct.pack('<2I', 0x03EA0101, 0x00000A00), 2001)
        gscd = section(b'GSCD', gsac + b'EOFC' + struct.pack('<3I', 16, 0, 0), 1)
        body = section(b'GSHD', b'') + gscd + section(b'GSDT', struct.pack('<2i', 34, 127))
        data = b'GSCF' + struct.pack('<3I', 16, len(body), 1) + body
        self.assertEqual(safe_values(data), [34, 127])
        self.assertEqual(safe_sections(data)[b'GSDT'][1], 8)
        self.assertEqual(opcodes(data), [1002])

    def test_rejects_bad_section_without_looping(self):
        data = b'GSCF' + struct.pack('<3I', 16, 16, 1) + b'GSHD' + struct.pack('<3I', 0, 0, 0)
        self.assertEqual(safe_sections(data), {})
        self.assertEqual(safe_values(data), [])


if __name__ == '__main__':
    unittest.main()
