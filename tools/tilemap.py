#!/usr/bin/env python3
"""
tilemap.py — render one bgdat layer of a course to a PNG tilemap.

Pipeline (all verified against 01-01):
    courseN_bgdatL{layer}.bin   run-length tile placements:
        10-byte BE records (u16 type, x, y, w, h) in tile units,
        terminated by type == 0xFFFF.  type bits 12-15 = tileset slot,
        bits 0-11 = tile index inside that tileset's atlas.
    courseN.bin block 0         tileset names per slot (Pa0_*, Pa1_*, Pa2_*).
    Stage/Texture/{name}.arc    {name}_tex.bin.LZ -> LZS11 -> RGB5A3 texels,
        untiled from 4x4-pixel blocks into a 1024x256 atlas.
    atlas                       32x8 cells of 32x32 px; tile n is the 24x24
        crop at ((n%32)*32+4, (n//32)*32+4)  (Jake, 2026-12-16).

Usage:
    python3 tools/tilemap.py [--course 01-01] [--layer 1]
                             [--spacing 32] [--tile cell|crop] [--outdir DIR]
"""

import argparse
import os
import struct
import sys

from u8 import read_archive
from lz11 import decompress
from texture import decode_rgb5a3, render_blocked

STAGE_DIR = "extracted/files/Stage"
TEX_DIR = "extracted/files/Stage/Texture"
ATLAS_W, ATLAS_H = 1024, 256
CELL = 32
TILE = 24
BORDER = 4


def tileset_names(d):
    """Block 0 of the course script: 32-byte name slots."""
    (off, size) = struct.unpack_from(">II", d, 0)
    blk = d[off:off + size]
    names = []
    for s in range(0, size, 32):
        nm = blk[s:s + 32].split(b"\x00")[0].decode("ascii", "replace")
        names.append(nm)
    while names and not names[-1]:      # a slot in the middle may be empty: it keeps its place
        names.pop()
    return names


def load_atlas(name):
    """Decompress + untile a tileset's texture into a 1024x256 RGBA image."""
    arc, blob = read_archive(os.path.join(TEX_DIR, name + ".arc"))
    member = f"{name}_tex.bin.LZ"
    lz = arc.get(member).read(blob)
    pixels = decode_rgb5a3(decompress(lz))
    return render_blocked(pixels, ATLAS_W, ATLAS_H, "row")


def build_grid(recs):
    """Painter's-order fill of (tx, ty) -> (slot, tile)."""
    grid = {}
    for t, x, y, w, h in recs:
        slot, tile = t >> 12, t & 0x0FFF
        for ty in range(y, y + h):
            for tx in range(x, x + w):
                grid[(tx, ty)] = (slot, tile)
    return grid


def render(grid, atlases, spacing, tile_mode):
    from PIL import Image

    minx = min(tx for tx, _ in grid)
    miny = min(ty for _, ty in grid)
    maxx = max(tx for tx, _ in grid)
    maxy = max(ty for _, ty in grid)
    tw = CELL if tile_mode == "cell" else TILE
    img = Image.new("RGBA", ((maxx - minx + 1) * spacing,
                             (maxy - miny + 1) * spacing))
    for (tx, ty), (slot, tile) in grid.items():
        atlas = atlases[slot]
        cx, cy = (tile % 32) * CELL, (tile // 32) * CELL
        if tile_mode == "crop":
            cx, cy = cx + BORDER, cy + BORDER
        img.paste(atlas.crop((cx, cy, cx + tw, cy + tw)),
                  ((tx - minx) * spacing, (ty - miny) * spacing),
                  atlas.crop((cx, cy, cx + tw, cy + tw)))
    return img, (maxx - minx + 1, maxy - miny + 1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--course", default="01-01")
    ap.add_argument("--layer", type=int, default=1)
    ap.add_argument("--spacing", type=int, default=32)
    ap.add_argument("--tile", choices=("cell", "crop"), default="cell")
    ap.add_argument("--outdir", default="../nsmbw-3ds-scratch/tilemaps")
    args = ap.parse_args()

    arc, blob = read_archive(os.path.join(STAGE_DIR, args.course + ".arc"))
    course = arc.get("course1.bin").read(blob)
    names = tileset_names(course)
    print("tileset names:", names)

    lname = f"course1_bgdatL{args.layer}.bin"
    ld = arc.get(lname).read(blob)
    recs = []
    off = 0
    while off + 10 <= len(ld):
        (t, x, y, w, h) = struct.unpack_from(">5H", ld, off)
        if t == 0xFFFF:
            break
        recs.append((t, x, y, w, h))
        off += 10
    print(f"{lname}: {len(recs)} records")

    slots = sorted({t >> 12 for t, _, _, _, _ in recs})
    atlases = {s: load_atlas(names[s]) for s in slots}

    grid = build_grid(recs)
    img, (gw, gh) = render(grid, atlases, args.spacing, args.tile)
    os.makedirs(args.outdir, exist_ok=True)
    out = os.path.join(args.outdir,
                       f"{args.course}_L{args.layer}_{args.spacing}px_{args.tile}.png")
    img.save(out)
    print(f"grid {gw}x{gh} tiles, {len(grid)} filled -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())