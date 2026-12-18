#!/usr/bin/env python3
"""
spritestats.py - which course sprites the game code does not handle yet.

Reads the level packages tools/mklevels.py wrote (romfs/lv/*.lvl), counts
every sprite type, and marks the ones the C sources already know: the
O_* ids of source/objects.c and the TYPE_* ids of source/enemies.h. The
unhandled ones are listed most-used first with the courses they appear in,
so the missing enemies and objects can be added by how much they matter.

Usage:
    python3 tools/spritestats.py [--lv build/romfs/lv] [--top 60]
"""

import argparse
import collections
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HEAD = struct.Struct("<4sHHHHHHHHIh")


def handled_ids():
    ids = {}
    for path, pat in (("source/objects.c", r"\b(O_[A-Z0-9_]+)\s*=\s*(\d+)"),
                      ("source/enemies.h", r"#define\s+(TYPE_[A-Z0-9_]+)\s+(\d+)")):
        text = (ROOT / path).read_text()
        for name, val in re.findall(pat, text):
            ids.setdefault(int(val), name)
    return ids


def sprites_of(blob):
    magic, w, h, sw, sh, cols, n, tlim, nh, bg, used = HEAD.unpack_from(blob, 0)
    if magic != b"NLV2":
        raise ValueError("not a level package")
    p = HEAD.size + 4 * 8                       # four LvAnim records
    nspr, nent, nzone = struct.unpack_from("<HHH", blob, p)
    p += 6
    p += 4 * w * h * 2                          # three layers and the collision map
    p += (nh * 24 + 1) & ~1                     # height table
    out = []
    for i in range(nspr):
        t, x, y = struct.unpack_from("<HHH", blob, p + i * 12)
        out.append(t)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lv", default=str(ROOT / "build/romfs/lv"))
    ap.add_argument("--top", type=int, default=60)
    args = ap.parse_args()
    known = handled_ids()
    count = collections.Counter()
    where = collections.defaultdict(set)
    files = sorted(Path(args.lv).glob("*.lvl"))
    if not files:
        sys.exit(f"no .lvl files in {args.lv} (run make first)")
    for f in files:
        try:
            for t in sprites_of(f.read_bytes()):
                count[t] += 1
                where[t].add(f.stem[:5])
        except (ValueError, struct.error) as e:
            print(f"{f.name}: {e}", file=sys.stderr)
    total = sum(count.values())
    miss = [(t, c) for t, c in count.most_common() if t not in known]
    print(f"{len(files)} areas, {total} sprites, {len(count)} types; "
          f"{len(count) - len(miss)} types known to the code, {len(miss)} not")
    for t, c in miss[:args.top]:
        cs = sorted(where[t])
        print(f"  sprite {t:4d}: {c:4d} uses in {len(cs):3d} courses  e.g. {', '.join(cs[:6])}")


if __name__ == "__main__":
    main()
