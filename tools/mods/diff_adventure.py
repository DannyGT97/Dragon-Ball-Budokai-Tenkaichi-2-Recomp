"""Compare adventure GSCF scripts without copying script contents to the repository.

    python tools/mods/diff_adventure.py <retail.iso> <dx.iso> [--csv work/adventure/diff.csv]

The CSV reports changed archive entries, section lengths, byte counts, changed GSDT
word indexes, and the GSAC opcodes present on each disc. GSDT indexes are raw values;
this tool does not guess their meaning. See docs/plans/mods/ADVENTURE_PLAN.md.
"""
import argparse
import csv
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools' / 'mods'))
sys.path.insert(0, str(ROOT / 'tools' / 'ps2recomp'))
from compare_afs import Archive  # noqa: E402
import story_scenes  # noqa: E402


def read_entry(archive, stream, index):
    offset, size = archive.entries[index]
    stream.seek(archive.base + offset)
    return stream.read(size)


def section_lengths(data):
    return {tag.decode('ascii', 'replace'): size for tag, (_, size) in safe_sections(data).items()}


def safe_sections(data):
    """The retail archive includes non-scene GSC entries; reject malformed headers safely."""
    if data[:4] != b'GSCF' or len(data) < 16:
        return {}
    end = min(len(data), 16 + int.from_bytes(data[8:12], 'little'))
    at, found = int.from_bytes(data[4:8], 'little'), {}
    while at + 16 <= end:
        tag = data[at:at + 4]
        header = int.from_bytes(data[at + 4:at + 8], 'little')
        size = int.from_bytes(data[at + 8:at + 12], 'little')
        next_at = at + header + size
        if header < 16 or next_at <= at or next_at > end:
            break
        if tag != b'EOFC':
            found[tag] = (at + header, size)
        at = next_at
    return found


def safe_values(data):
    start, size = safe_sections(data).get(b'GSDT', (0, 0))
    if not size or start + size > len(data) or size % 4:
        return []
    import struct
    return list(struct.unpack_from(f'<{size // 4}i', data, start))


def opcodes(data):
    start, size = safe_sections(data).get(b'GSCD', (0, 0))
    end, found = start + size, set()
    at = start
    while at + 16 <= end:
        tag = data[at:at + 4]
        header = int.from_bytes(data[at + 4:at + 8], 'little')
        length = int.from_bytes(data[at + 8:at + 12], 'little')
        if header < 16 or at + header + length > end:
            break
        if tag == b'GSAC':
            try:
                found.update(op for op, _ in story_scenes.instructions(data[at + header:at + header + length]))
            except (ValueError, struct.error):
                pass
        at += header + length
    return sorted(found)


def compare(base_path, dx_path):
    base = Archive(base_path, 'DATA/ZS2US_1.AFS')
    dx = Archive(dx_path, 'DATA/ZS2US_1.AFS')
    rows = []
    with open(base_path, 'rb') as rb, open(dx_path, 'rb') as rd:
        for index in range(min(len(base.entries), len(dx.entries))):
            name = dx.names[index]
            if not name.startswith('GSC'):
                continue
            old, new = read_entry(base, rb, index), read_entry(dx, rd, index)
            if old == new:
                continue
            try:
                old_values, new_values = safe_values(old), safe_values(new)
            except Exception:
                old_values, new_values = [], []
            changed_words = [str(n) for n, (a, b) in enumerate(zip(old_values, new_values)) if a != b]
            if len(old_values) != len(new_values):
                changed_words.append(f'length:{len(old_values)}->{len(new_values)}')
            byte_diffs = sum(a != b for a, b in zip(old, new)) + abs(len(old) - len(new))
            rows.append({
                'entry': index, 'dx_name': name, 'retail_size': len(old), 'dx_size': len(new),
                'differing_bytes': byte_diffs,
                'retail_GSDT_words': len(old_values), 'dx_GSDT_words': len(new_values),
                'changed_GSDT_indexes': ';'.join(changed_words),
                'retail_sections': ';'.join(f'{k}:{v}' for k, v in sorted(section_lengths(old).items())),
                'dx_sections': ';'.join(f'{k}:{v}' for k, v in sorted(section_lengths(new).items())),
                'retail_opcodes': ';'.join(map(str, opcodes(old))),
                'dx_opcodes': ';'.join(map(str, opcodes(new))),
            })
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('retail', type=Path)
    parser.add_argument('dx', type=Path)
    parser.add_argument('--csv', type=Path, default=ROOT / 'work' / 'adventure' / 'diff.csv')
    args = parser.parse_args()
    rows = compare(args.retail, args.dx)
    args.csv.parent.mkdir(parents=True, exist_ok=True)
    fields = ['entry', 'dx_name', 'retail_size', 'dx_size', 'differing_bytes', 'retail_GSDT_words',
              'dx_GSDT_words', 'changed_GSDT_indexes', 'retail_sections', 'dx_sections', 'retail_opcodes', 'dx_opcodes']
    with args.csv.open('w', newline='', encoding='utf-8') as output:
        writer = csv.DictWriter(output, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)
    print(f'{len(rows)} changed GSC entries; {args.csv}')


if __name__ == '__main__':
    main()
