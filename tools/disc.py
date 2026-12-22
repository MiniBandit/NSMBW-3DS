#!/usr/bin/env python3
"""Unpack your own New Super Mario Bros. Wii disc image: python3 tools/disc.py <image> [--out extracted]

Reads ISO, WBFS, RVZ (Dolphin) and NKit images, on any system, and writes the game's
files to <out>/files. The image is only read, never changed. Encrypted images need the
pycryptodome package; RVZ needs zstandard on Python older than 3.14.
"""
import argparse
import functools
import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nkit import entries  # noqa: E402

GAME = b"SMNE01"
MAGIC = 0x5D1C9EA3
COMMON_KEY = bytes.fromhex("ebe42a225e8593e448d9c5457381aaf7")
SECTOR, DATA = 0x8000, 0x7C00            # a sector on the disc, and the data in it


class DiscError(Exception):
    pass


def be32(b, o=0):
    return struct.unpack_from(">I", b, o)[0]


class Plain:
    """An ISO: the disc byte for byte."""
    def __init__(self, f):
        self.f = f

    def read(self, off, n):
        self.f.seek(off)
        b = self.f.read(n)
        if len(b) != n:
            raise DiscError("the disc image ends too early: it is damaged or not fully copied")
        return b


class Wbfs(Plain):
    """A WBFS file: only the blocks in use, with a table of where each one is."""
    def __init__(self, f):
        super().__init__(f)
        head = super().read(0, 0x200)
        self.block = 1 << head[9]
        slot = next((s for s in head[12:] if s), 0)
        if not slot:
            raise DiscError("this WBFS file is empty")
        n = 143432 * 2 * SECTOR // self.block
        self.table = struct.unpack(f">{n}H", super().read(slot * (1 << head[8]) + 0x100, n * 2))

    def read(self, off, n):
        out = b""
        while n:
            k, at = divmod(off, self.block)
            take = min(n, self.block - at)
            if k >= len(self.table):
                raise DiscError("this WBFS file is damaged")
            where = self.table[k]
            out += super().read(where * self.block + at, take) if where else bytes(take)
            off += take
            n -= take
        return out


class Encrypted:
    """The game partition of an ISO or WBFS: sectors of 0x7C00 bytes, each checked."""
    def __init__(self, disc, part, head):
        try:
            from Crypto.Cipher import AES
        except ImportError:
            raise DiscError("this image needs the pycryptodome package: pip install pycryptodome")
        self.aes, self.disc = AES, disc
        self.base = part + be32(head, 0x2B8) * 4
        self.key = AES.new(COMMON_KEY, AES.MODE_CBC, head[0x1DC:0x1E4] + bytes(8)).decrypt(head[0x1BF:0x1CF])

    @functools.lru_cache(maxsize=64)
    def sector(self, k):
        raw = self.disc.read(self.base + k * SECTOR, SECTOR)
        data = self.aes.new(self.key, self.aes.MODE_CBC, raw[0x3D0:0x3E0]).decrypt(raw[0x400:])
        sums = self.aes.new(self.key, self.aes.MODE_CBC, bytes(16)).decrypt(raw[:0x400])
        for j in range(31):
            if hashlib.sha1(data[j * 0x400:(j + 1) * 0x400]).digest() != sums[j * 20:(j + 1) * 20]:
                raise DiscError("the disc image is damaged (a checksum in it is wrong): dump the disc again")
        return data

    def read(self, off, n):
        out = []
        while n:
            k, at = divmod(off, DATA)
            take = min(n, DATA - at)
            out.append(self.sector(k)[at:at + take])
            off += take
            n -= take
        return b"".join(out)


class Offset:
    """A partition that is already plain data (NKit, RVZ)."""
    def __init__(self, read):
        self.read = read


def open_game(f):
    """The disc's first bytes and a reader for its game partition."""
    f.seek(0)
    start = f.read(0x220)
    rvz = None
    if start[:4] == b"RVZ\x01":
        import rvz as rvzmod
        try:
            disc = rvz = rvzmod.Rvz(f)
        except ValueError as e:
            raise DiscError(str(e))
    elif start[:4] == b"WBFS":
        disc = Wbfs(f)
    elif start[:4] in (b"WIA\x01", b"CISO") or start[:3] == b"\x01\xc0\x0b":
        raise DiscError("this kind of image can't be read: convert it to ISO or RVZ in Dolphin")
    else:
        disc = Plain(f)
    head = disc.read(0, 0x80)
    if be32(head, 0x18) != MAGIC:
        raise DiscError("this is not a Wii disc image")
    if head[:6] != GAME:
        name = head[:6].decode("ascii", "replace")
        hint = " (another region's disc)" if head[:3] == GAME[:3] else ""
        raise DiscError(f"this is {name}{hint}; the port needs New Super Mario Bros. Wii, USA (SMNE01)")
    part = None
    for group in range(4):
        n, table = struct.unpack(">II", disc.read(0x40000 + group * 8, 8))
        for i in range(min(n, 32)):
            where, kind = struct.unpack(">II", disc.read(table * 4 + i * 8, 8))
            if kind == 0 and part is None:
                part = where * 4
    if part is None:
        raise DiscError("the image has no game partition")
    phead = disc.read(part, 0x2C0)
    base = part + be32(phead, 0x2B8) * 4
    if rvz:
        return head, Offset(lambda off, n: rvz.read_partition(base, off, n))
    if start[0x200:0x204] == b"NKIT" and be32(disc.read(base, 0x20), 0x18) == MAGIC:
        return head, Offset(lambda off, n: disc.read(base + off, n))
    return head, Encrypted(disc, part, phead)


def extract(image, out, progress=None):
    """Write the game's files to out/files; returns (revision, files, bytes)."""
    with open(image, "rb") as f:
        try:
            head, game = open_game(f)
            boot = game.read(0, 0x440)
            if boot[:6] != head[:6]:
                raise DiscError("the image's game partition can't be read: it is damaged")
            files = list(entries(game.read(be32(boot, 0x424) * 4, be32(boot, 0x428) * 4)))
            total, done = sum(s for _, _, s in files), 0
            for path, off, size in files:
                to = os.path.join(out, "files", path)
                os.makedirs(os.path.dirname(to), exist_ok=True)
                with open(to, "wb") as o:
                    at = 0
                    while at < size:
                        n = min(size - at, 1 << 22)
                        o.write(game.read(off + at, n))
                        at += n
                        done += n
                        if progress:
                            progress(done, total)
        except ValueError as e:          # rvz.py
            raise DiscError(str(e))
    return head[7], len(files), total


def main():
    ap = argparse.ArgumentParser(description="Unpack a New Super Mario Bros. Wii (USA) disc image.")
    ap.add_argument("image")
    ap.add_argument("--out", default="extracted")
    args = ap.parse_args()
    try:
        rev, n, total = extract(args.image, args.out)
    except (DiscError, OSError) as e:
        sys.exit(f"error: {e}")
    print(f"SMNE01 revision {rev}: {n} files, {total / 1e6:.1f} MB -> {args.out}/files")


if __name__ == "__main__":
    main()
