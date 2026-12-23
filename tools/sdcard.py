#!/usr/bin/env python3
"""
sdcard.py - copy what the 3DS program needs at runtime onto an SD card.

The courses are packed into the .3dsx, but the 3D models, parallax backgrounds,
menus and world maps are read from sdmc:/nsmbw/files. Files that are already
there with the same size and time are skipped.

Usage:
    python3 tools/sdcard.py --sd <card root> [--src extracted/files] [--app X.3dsx]
"""
import argparse
import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIRS = ["Object", "Layout", "US", "WorldMap", "MovieDemo"]     # what source/*.c opens


def same(a, b):
    if not os.path.exists(b):
        return False
    sa, sb = os.stat(a), os.stat(b)
    return sa.st_size == sb.st_size and abs(sa.st_mtime - sb.st_mtime) <= 2   # FAT: 2 s steps


def copy_tree(src, dst):
    copied = kept = 0
    for d, _, files in os.walk(src):
        out = os.path.join(dst, os.path.relpath(d, src))
        os.makedirs(out, exist_ok=True)
        for f in files:
            a, b = os.path.join(d, f), os.path.join(out, f)
            if same(a, b):
                kept += 1
            else:
                shutil.copy2(a, b)
                copied += 1
    return copied, kept


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--sd", required=True)
    ap.add_argument("--src", default=os.path.join(ROOT, "extracted", "files"))
    ap.add_argument("--app")
    args = ap.parse_args()
    if not os.path.isdir(args.sd):
        sys.exit(f"error: no SD card folder at {args.sd}")
    missing = [d for d in DIRS if not os.path.isdir(os.path.join(args.src, d))]
    if missing:
        sys.exit(f"error: {args.src} has no {', '.join(missing)} (see docs/DISC.md)")
    for d in DIRS:
        c, k = copy_tree(os.path.join(args.src, d), os.path.join(args.sd, "nsmbw", "files", d))
        print(f"{d}: {c} copied, {k} already there")
    if args.app:
        os.makedirs(os.path.join(args.sd, "3ds"), exist_ok=True)
        shutil.copy2(args.app, os.path.join(args.sd, "3ds"))
        print(f"app: 3ds/{os.path.basename(args.app)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
