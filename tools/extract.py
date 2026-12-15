#!/usr/bin/env python3
"""
extract.py — asset converter entry point for the NSMBWii -> 3DS port.

Input is the directory produced by `wit extract` on the SMNE01 WBFS dump
(the raw Wii filesystem). This script inventories the game's .arc archives
so the World 1-1 pipeline (plan T5/T6) knows exactly which files exist and
how big they are before any SZS/BRRES decompression is attempted.

Usage:
    python3 tools/extract.py                 # default src=extracted/, out=assets/
    python3 tools/extract.py --src extracted --out assets
    python3 tools/extract.py --list 1-1      # filter catalog to a substring

Stdlib only — runs on the system python3, no pip installs.
"""

import argparse
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_SRC = os.path.join(ROOT, "extracted")
DEFAULT_OUT = os.path.join(ROOT, "assets")


def human(n):
    for unit in ("B", "KB", "MB", "GB"):
        if n < 1024 or unit == "GB":
            return f"{n:.1f} {unit}" if unit != "B" else f"{n} B"
        n /= 1024


def collect(src):
    """Walk src and return a list of (relpath, size) for every .arc file."""
    arcs = []
    for dirpath, _dirnames, filenames in os.walk(src):
        for name in filenames:
            if name.lower().endswith(".arc"):
                full = os.path.join(dirpath, name)
                rel = os.path.relpath(full, src)
                arcs.append((rel, os.path.getsize(full)))
    arcs.sort()
    return arcs


def main():
    ap = argparse.ArgumentParser(description="Inventory NSMBWii .arc archives from a wit-extracted disc.")
    ap.add_argument("--src", default=DEFAULT_SRC, help="wit-extracted Wii filesystem directory")
    ap.add_argument("--out", default=DEFAULT_OUT, help="output directory for the catalog")
    ap.add_argument("--list", metavar="FILTER", help="only print entries whose path contains FILTER")
    args = ap.parse_args()

    if not os.path.isdir(args.src):
        sys.exit(f"error: source directory not found: {args.src}\n"
                 f"       run `wit extract <dump> extracted` first.")

    arcs = collect(args.src)
    total = sum(sz for _p, sz in arcs)

    if args.list:
        f = args.list.lower()
        arcs = [a for a in arcs if f in a[0].lower()]

    # Print the catalog.
    for rel, sz in arcs:
        print(f"{human(sz):>10}  {rel}")
    print(f"\n{len(arcs)} .arc archives, {human(total)} total"
          + (f" (filter: {args.list!r})" if args.list else ""))

    # Write a machine-readable catalog for the T5/T6 steps to consume.
    os.makedirs(args.out, exist_ok=True)
    catalog_path = os.path.join(args.out, "arc_catalog.txt")
    with open(catalog_path, "w") as fh:
        for rel, sz in arcs:
            fh.write(f"{sz}\t{rel}\n")
    print(f"catalog written to {catalog_path}")


if __name__ == "__main__":
    main()