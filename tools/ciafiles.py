#!/usr/bin/env python3
"""Folder for the CIA's insides: python3 tools/ciafiles.py <romfs> <extracted/files> <out>

The built romfs plus the disc folders the game reads while running (sdcard.py's
list) under files/, so the installed game needs nothing on the SD card. Files are
hard links where possible: no second copy on disk.
"""
import os
import re
import shutil
import sys

from sdcard import DIRS


def link(a, b):
    try:
        os.link(a, b)
    except OSError:
        shutil.copy2(a, b)
    return b


def main():
    romfs, src, out = sys.argv[1:4]
    missing = [d for d in DIRS if not os.path.isdir(os.path.join(src, d))]
    if missing:
        sys.exit(f"error: {src} has no {', '.join(missing)} (see docs/DISC.md)")
    if os.path.isdir(out):
        shutil.rmtree(out)
    skip = shutil.ignore_patterns(".*")
    shutil.copytree(romfs, out, copy_function=link, ignore=skip)
    for d in DIRS:
        shutil.copytree(os.path.join(src, d), os.path.join(out, "files", d), copy_function=link, ignore=skip)
    # data.txt: version, files, bytes (source/unpack.c copies all this to the SD card)
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "..", "source", "gamefiles.h")) as f:
        version = int(re.search(r"#define DATA_VERSION (\d+)", f.read()).group(1))
    sizes = [os.path.getsize(os.path.join(d, n)) for d, _, names in os.walk(out) for n in names]
    with open(os.path.join(out, "data.txt"), "w") as f:
        f.write(f"{version} {len(sizes)} {sum(sizes)}\n")


if __name__ == "__main__":
    main()
