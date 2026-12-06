"""Names the places in a debug log's stutters.log (the "game thread:" lines, host/debug_log.h) with the linker's map file.

Usage: name_stutters.py STUTTERS MAP [--out FILE]

Each "+0xOFFSET" (an offset in the program) becomes the function holding it; modules in brackets stay as they are. Without --out the
named log is printed.
"""
import argparse
import bisect
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from profile_report import read_map  # noqa: E402


def namer(symbols):
    addresses = [address for address, _ in symbols]

    def name(offset):
        at = bisect.bisect_right(addresses, offset) - 1
        return symbols[at][1] if at >= 0 else f'+0x{offset:x}'
    return name


def name_line(line, name):
    if 'game thread:' not in line:
        return line
    return re.sub(r'\+0x([0-9a-fA-F]+)', lambda m: name(int(m.group(1), 16)), line)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('stutters', type=Path)
    parser.add_argument('map', type=Path)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    name = namer(read_map(args.map))
    text = ''.join(name_line(line, name) for line in args.stutters.read_text(encoding='utf-8', errors='replace').splitlines(keepends=True))
    if args.out:
        args.out.write_text(text, encoding='utf-8')
    else:
        sys.stdout.write(text)


if __name__ == '__main__':
    main()
