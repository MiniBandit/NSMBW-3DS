#!/usr/bin/env python3
"""Tile sheets for the console: python3 tools/mksheets.py <tex3ds> <png dir> <out dir>

Every PNG that is newer than its .t3x is converted, four at a time.
"""
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor


def main():
    tex3ds, src, out = sys.argv[1:4]
    jobs = []
    for name in sorted(os.listdir(src)):
        if not name.endswith(".png"):
            continue
        png, t3x = os.path.join(src, name), os.path.join(out, name[:-4] + ".t3x")
        if not os.path.exists(t3x) or os.path.getmtime(png) > os.path.getmtime(t3x):
            jobs.append((png, t3x, "etc1a4" if name.startswith("hill_") else "rgba8"))

    def one(job):
        png, t3x, fmt = job
        for wait in (0.5, 2, 0):         # again if it fails: a virus scanner can hold a new file
            r = subprocess.run([tex3ds, "-f", fmt, "-z", "auto", "-o", t3x, png], capture_output=True, text=True,
                               errors="replace")
            if not r.returncode and os.path.isfile(t3x) and os.path.getsize(t3x):
                return None
            time.sleep(wait)
        if r.returncode and os.path.exists(t3x):
            os.remove(t3x)
        return f"{png}: {r.stderr.strip() or 'tex3ds wrote nothing'}"

    with ThreadPoolExecutor(4) as pool:
        bad = [e for e in pool.map(one, jobs) if e]
    print(f"{len(jobs)} sheets converted")
    if bad:
        sys.exit("error: " + "\n".join(bad))


if __name__ == "__main__":
    main()
