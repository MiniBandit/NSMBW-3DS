#!/usr/bin/env python3
"""Refuses a quick update that carries anything of the game's.
Usage: checkupdate.py update.cia program.elf file-that-must-not-be-inside..."""
import os
import struct
import sys

LIMIT = 8 << 20      # the program is about 3 MB
MARKS = (b"bres", b"RSTM", b"RSAR", b"RLYT", b"RLAN", b"\x55\xaa\x38\x2d")


def is_level(b):
    """The mark, a digit, then sizes of a map and of its sheet of tiles that make sense
    (mklevels.py). The program holds the mark too, with anything behind it."""
    w, h, sw, sh = struct.unpack_from("<4H", b.ljust(24, b"\0"), 4)
    sheet = (64, 128, 256, 512, 1024)
    return b[3:4].isdigit() and 0 < w <= 2048 and 0 < h <= 1024 and sw in sheet and sh in sheet


def is_tune(b):
    """A tune's bytes match its length: 8 for every 14 samples (mkmusic.py)."""
    rate, samples, _, _, size = struct.unpack_from("<5I", b.ljust(24, b"\0"), 4)
    return 8000 <= rate <= 48000 and samples > 0 and abs(size - samples * 8 // 14) < 256


def main():
    cia, elf, *banned = sys.argv[1:]
    bad = []
    if os.path.getsize(cia) > LIMIT:
        bad.append(f"it is {os.path.getsize(cia) >> 20} MB")
    data = {"update": open(cia, "rb").read(), "program": open(elf, "rb").read()}
    for path in banned:
        body = open(path, "rb").read()
        mid = body[len(body) // 2:len(body) // 2 + 64]
        for where, blob in data.items():
            if mid in blob or body[:256] in blob:
                bad.append(f"{os.path.basename(path)} is in the {where}")
    # a real file has its header at an aligned place, followed by more than text; the
    # program itself holds these marks only as short strings to compare with
    for mark in MARKS:
        for where, blob in data.items():
            at = blob.find(mark)
            while at >= 0:
                size = int.from_bytes(blob[at + 8:at + 12], "big")
                if at % 16 == 0 and blob[at + 4:at + 6] in (b"\xfe\xff", b"\xff\xfe") and size > 256:
                    bad.append(f"a {mark!r} file is in the {where}")
                    break
                at = blob.find(mark, at + 1)
    # the files made from the disc
    for where, blob in data.items():
        for mark, looks, what in ((b"NLV", is_level, "level"), (b"MUS1", is_tune, "tune")):
            at = blob.find(mark)
            while at >= 0:
                if looks(blob[at:at + 24]):
                    bad.append(f"a {what} is in the {where}")
                    break
                at = blob.find(mark, at + 1)
    if bad:
        os.remove(cia)
        sys.exit("error: not a clean update, removed: " + "; ".join(bad))
    print(f"update ok: {os.path.getsize(cia) / 1e6:.1f} MB, program only")


if __name__ == "__main__":
    main()
