"""Byte pair encoding (Philip Gage's scheme), as the game's compressed files use it (docs/plans/mods/ROSTER_PLAN.md).

A compressed file: its expanded size and its compressed size (32-bit little-endian words), then blocks. A block: the pair table
(a count byte: above 127, that many minus 127 codes stand for themselves and are skipped; else a code, then the byte pair the
code stands for unless the left byte is the code itself; until all 256 codes are given), then the block's length (16 bits,
big-endian) and its bytes, each expanded through the table.

    python tools/mods/bpe.py <file> <output>   expands a compressed file
"""
import struct
import sys


def expand(data):
    size, packed = struct.unpack_from('<II', data)
    source = memoryview(data)[8:8 + packed]
    out = bytearray()
    at = 0
    while at < len(source):
        left = list(range(256))
        right = [0] * 256
        code = 0
        while code < 256:
            count = source[at]
            at += 1
            if count > 127:
                code += count - 127
                count = 0
                if code == 256:
                    break
            for _ in range(count + 1):
                left[code] = source[at]
                at += 1
                if left[code] != code:
                    right[code] = source[at]
                    at += 1
                code += 1
        length = source[at] << 8 | source[at + 1]
        at += 2
        stack = []
        for byte in source[at:at + length]:
            stack.append(byte)
            while stack:
                value = stack.pop()
                if left[value] == value:
                    out.append(value)
                else:
                    stack.append(right[value])
                    stack.append(left[value])
        at += length
    if len(out) != size:
        raise ValueError(f'expanded {len(out)} bytes, the header says {size}')
    return bytes(out)


if __name__ == '__main__':
    with open(sys.argv[1], 'rb') as f:
        data = f.read()
    with open(sys.argv[2], 'wb') as f:
        f.write(expand(data))
