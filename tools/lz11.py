#!/usr/bin/env python3
"""
lz11.py — decompressor for the Wii "LZ11/LZS11" (.LZ) format used by
NSMBWii stage files (e.g. Pa1_nohara_tex.bin.LZ).

Format (cross-checked against Treeki/Reggie's public lz77.py):
    byte 0      magic 0x11
    bytes 1-3   decompressed size, low 24 bits (LE u32 at offset 0 >> 8);
                if that is 0, a full LE u32 size follows at offset 4
    bytes 4+    LZS11 stream: flag byte, then 8 tokens per flag bit.
                Token = literal byte, or a back-reference:
                    first < 0x10:  pos = ((second & 0xF) << 8) | third, +1
                                   len = ((first & 0xF) << 4) | (second >> 4), +17
                    0x10 <= first < 0x20:  pos = ((third & 0xF) << 8) | fourth, +1
                                   len = (second << 4) | ((first & 0xF) << 12)
                                         | (third >> 4), +273
                    first >= 0x20:  pos = ((first & 0xF) << 8) | second, +1
                                   len = (first >> 4) + 1
                Back-references may overlap the output (byte-by-byte copy).

Usage:
    python3 tools/lz11.py in.LZ [out.bin]
"""

import struct
import sys


def decompress(data: bytes) -> bytes:
    if len(data) < 4 or data[0] != 0x11:
        raise ValueError("not an LZ11 stream (magic != 0x11)")
    (hdr,) = struct.unpack_from("<I", data, 0)
    size = hdr >> 8
    off = 4
    if size == 0:
        (size,) = struct.unpack_from("<I", data, off)
        off += 4
    out = bytearray()
    while len(out) < size and off < len(data):
        flags = data[off]
        off += 1
        for i in range(8):
            if len(out) >= size or off >= len(data):
                break
            if flags & (1 << (7 - i)):
                first = data[off]
                second = data[off + 1]
                off += 2
                if first < 0x10:
                    third = data[off]
                    off += 1
                    pos = (((second & 0xF) << 8) | third) + 1
                    copylen = (((first & 0xF) << 4) | (second >> 4)) + 17
                elif first < 0x20:
                    third = data[off]
                    fourth = data[off + 1]
                    off += 2
                    pos = (((third & 0xF) << 8) | fourth) + 1
                    copylen = (((second << 4) | ((first & 0xF) << 12))
                               | (third >> 4)) + 273
                else:
                    pos = (((first & 0xF) << 8) | second) + 1
                    copylen = (first >> 4) + 1
                if pos > len(out):
                    raise ValueError(f"bad back-reference at out={len(out)}")
                for _ in range(copylen):  # byte-by-byte: copies may overlap
                    out.append(out[len(out) - pos])
            else:
                out.append(data[off])
                off += 1
    if len(out) != size:
        raise ValueError(f"decompressed {len(out)} bytes, expected {size}")
    return bytes(out)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    src = sys.argv[1]
    with open(src, "rb") as f:
        data = f.read()
    out = decompress(data)
    if len(sys.argv) > 2:
        dst = sys.argv[2]
    else:
        dst = src.rsplit(".LZ", 1)[0] if src.endswith(".LZ") else src + ".out"
    with open(dst, "wb") as f:
        f.write(out)
    print(f"{src}: {len(data)} -> {len(out)} bytes -> {dst}")
    return 0


if __name__ == "__main__":
    sys.exit(main())