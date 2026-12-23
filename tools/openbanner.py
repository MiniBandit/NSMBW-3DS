#!/usr/bin/env python3
"""Stores a HOME Menu banner's model without packing it, so that the game can draw the
splash into it later (source/homeart.c). Usage: openbanner.py banner.bnr out.bnr"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lz11 import decompress  # noqa: E402


def store(d):
    out = bytearray(struct.pack("<I", len(d) << 8 | 0x11))
    for i in range(0, len(d), 8):
        out += b"\0" + d[i:i + 8]
    return bytes(out)


def reopen(b):
    model, sound = struct.unpack_from("<I", b, 8)[0], struct.unpack_from("<I", b, 0x84)[0]
    if b[:4] != b"CBMD" or any(b[12:0x84]):
        raise ValueError("not a banner with one model")
    head, z = bytearray(b[:model]), store(decompress(b[model:sound]))
    z += bytes(-(model + len(z)) % 32)
    struct.pack_into("<I", head, 0x84, model + len(z))
    return bytes(head) + z + b[sound:]


if __name__ == "__main__":
    with open(sys.argv[1], "rb") as f:
        made = reopen(f.read())
    with open(sys.argv[2], "wb") as f:
        f.write(made)
