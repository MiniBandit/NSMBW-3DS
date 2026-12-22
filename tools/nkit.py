#!/usr/bin/env python3
"""
nkit.py - extract the game files from an NKit Wii disc image (.nkit.iso).

NKit images hold the game partition as plain data (no encryption, no hash
blocks), so its file table can be read directly. Other image types (.wbfs, .iso)
need `wit extract` instead.

Usage:
    python3 tools/nkit.py NSMBW/game.nkit.iso [--out extracted]
"""
import argparse
import os
import struct
import sys


def read(f, off, n):
    f.seek(off)
    d = f.read(n)
    if len(d) != n:
        sys.exit(f"error: image ends early at {off:#x}")
    return d


def u32(d, o=0):
    return struct.unpack_from(">I", d, o)[0]


def data_partition(f):
    """Absolute offset of the game partition's data."""
    for table in range(4):
        n, off = struct.unpack(">II", read(f, 0x40000 + table * 8, 8))
        for i in range(n):
            part, kind = struct.unpack(">II", read(f, off * 4 + i * 8, 8))
            if kind == 0:
                return part * 4 + u32(read(f, part * 4 + 0x2B8, 4)) * 4
    sys.exit("error: no game partition")


def entries(fst):
    """Yield (path, offset, size) for every file in a Wii file table."""
    count = u32(fst, 8)
    names = count * 12
    stack = [(count, "")]
    for i in range(1, count):
        while i >= stack[-1][0]:
            stack.pop()
        w, off, size = struct.unpack_from(">III", fst, i * 12)
        s = names + (w & 0xFFFFFF)
        name = fst[s:fst.index(b"\0", s)].decode("shift_jis")
        if name in ("", ".", "..") or "/" in name or "\\" in name:
            sys.exit(f"error: bad file name {name!r}")
        path = os.path.join(stack[-1][1], name)
        if w >> 24:
            stack.append((size, path))
        else:
            yield path, off * 4, size


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("image")
    ap.add_argument("--out", default="extracted")
    args = ap.parse_args()
    with open(args.image, "rb") as f:
        head = read(f, 0, 0x220)
        if u32(head, 0x18) != 0x5D1C9EA3 or head[0x200:0x204] != b"NKIT":
            sys.exit("error: not an NKit Wii image (use wit extract)")
        base = data_partition(f)
        if u32(read(f, base + 0x18, 4)) != 0x5D1C9EA3:
            sys.exit("error: the partition is encrypted (use wit extract)")
        fst_off, fst_size = (v * 4 for v in struct.unpack(">II", read(f, base + 0x424, 8)))
        n = total = 0
        for path, off, size in entries(read(f, base + fst_off, fst_size)):
            out = os.path.join(args.out, "files", path)
            os.makedirs(os.path.dirname(out), exist_ok=True)
            with open(out, "wb") as o:
                o.write(read(f, base + off, size))
            n += 1
            total += size
    print(f"{n} files, {total / 1e6:.1f} MB -> {args.out}/files")


if __name__ == "__main__":
    main()
