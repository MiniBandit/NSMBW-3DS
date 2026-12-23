#!/usr/bin/env python3
"""Folder for the CIA's insides: python3 tools/ciafiles.py <romfs> <extracted/files> <out>

The built romfs plus the disc folders the game reads while running (sdcard.py's
list) under files/, so the installed game needs nothing on the SD card. Files are
hard links where possible: no second copy on disk. Then everything past the first course
is scrambled for the consoles in build/consoles.txt (vault.py).
"""
import os
import re
import shutil
import sys

import vault
from sdcard import DIRS


ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def link(a, b):
    try:
        os.link(a, b)
    except OSError:
        shutil.copy2(a, b)
    return b


def lock(out, key, codes):
    """Scramble what only the consoles with these codes may read."""
    for d, _, names in os.walk(out):
        for n in names:
            path = os.path.join(d, n)
            name = os.path.relpath(path, out).replace(os.sep, "/")
            if vault.is_free(name):
                continue
            with open(path, "rb") as f:
                data = f.read()
            os.remove(path)                  # it may be a link to the original
            with open(path, "wb") as f:
                f.write(vault.scramble(key, name, data))
    with open(os.path.join(out, "lock.bin"), "wb") as f:
        f.write(vault.lock_file(key, codes))


def gather(romfs, src, out, key=None, codes=()):
    missing = [d for d in DIRS if not os.path.isdir(os.path.join(src, d))]
    if missing:
        sys.exit(f"error: {src} has no {', '.join(missing)} (see docs/DISC.md)")
    if os.path.isdir(out):
        shutil.rmtree(out)
    skip = shutil.ignore_patterns(".*")
    shutil.copytree(romfs, out, copy_function=link, ignore=skip)
    for d in DIRS:
        shutil.copytree(os.path.join(src, d), os.path.join(out, "files", d), copy_function=link, ignore=skip)
    if codes:
        lock(out, key, codes)
    # data.txt: version, files, bytes (source/unpack.c copies all this to the SD card)
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "..", "source", "gamefiles.h")) as f:
        version = int(re.search(r"#define DATA_VERSION (\d+)", f.read()).group(1))
    sizes = [os.path.getsize(os.path.join(d, n)) for d, _, names in os.walk(out) for n in names]
    with open(os.path.join(out, "data.txt"), "w") as f:
        f.write(f"{version} {len(sizes)} {sum(sizes)}\n")


def main():
    codes = vault.load_codes(ROOT)
    if not codes:
        sys.exit("error: which 3DS is this for? Put its code in build/consoles.txt (docs/BUILDING.md)")
    gather(*sys.argv[1:4], vault.load_key(ROOT), codes)


if __name__ == "__main__":
    main()
