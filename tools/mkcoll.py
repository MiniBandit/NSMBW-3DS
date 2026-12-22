#!/usr/bin/env python3
"""
mkcoll.py - build the collision map for one course layer, for the 3DS player.

Expands the layer exactly like mk3dtex.py (same placement order, later
placements overwrite earlier ones), then looks every tile up in its tileset's
behaviour table (d_bgchk_{name}.bin: 256 x 8 bytes, one entry per atlas cell).

Behaviour bits used (read from the 1-1 tilesets, matched against the tile art):
    byte3 & 0x01  solid (ground, pipes, blocks)
    byte3 & 0x02  coin
    byte3 & 0x04  ? block (solid)
    byte3 & 0x10  brick (solid)
    byte3 & 0x20  floor slope (surface height taken from the tile art)
    byte3 & 0x40  ceiling slope (treated as solid)
    byte2 & 0x80  one-way platform (solid from above only)

Floor slopes and one-way platforms get a per-column surface height measured
from the tile art (first opaque pixel in each of the 24 columns), so the
player stands on what is drawn.

Writes under --outdir (default build/gen, gitignored - contains data derived
from the game):
    bg_coll.bin   u16 LE per map cell: low byte = type, high byte = height id
                  (for ? blocks: 0 = coin, else 1 + item id)
    bg_heights.bin  24 bytes per height id (surface y inside the tile, 0..23,
                    24 = no surface in that column)
    bg_sprites.bin  u16 LE (type, x, y) per course sprite, in pixels
    coll_meta.h   constants
    coll.S        .incbin wrappers

Usage:
    python3 tools/mkcoll.py [--course 01-01] [--layer 1] [--outdir DIR]
"""

import argparse
import os
import struct
import sys

from u8 import read_archive
from course import parse_bgdat, slot_of, obj_of
from render_bg import (tileset_names, load_objects, is_slope, expand,
                      expand_slope, STAGE_DIR, TEX_DIR, CELL, TILE, BORDER,
                      ATLAS_W)
from mk3dtex import load_atlas_pixels

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# collision types (keep in sync with source/player.h)
C_EMPTY, C_SOLID, C_ONEWAY, C_SLOPE, C_COIN, C_QBLOCK, C_BRICK, C_HARD, C_SPIKE, C_FENCE = range(10)
NO_SURFACE = 24


def classify(entry):
    b2, b3 = entry[2], entry[3]
    if b3 & 0x02:
        return C_COIN
    if b3 & 0x04:
        return C_QBLOCK
    if b3 & 0x10:
        return C_BRICK
    if b3 & 0x20:
        return C_SLOPE
    if b3 & 0x08:                   # stone and wooden blocks
        return C_HARD
    if b2 & 0x10:
        return C_SPIKE
    if b3 & (0x01 | 0x40) or b2 & 0x08:     # (the last: blocks with a corner missing)
        return C_SOLID
    if b2 & 0x80:
        return C_ONEWAY
    if b2 & 0x04 and not b3:
        return C_FENCE
    return C_EMPTY


def surface(atlas, idx):
    """Per-column y of the first opaque pixel of a 24x24 tile."""
    cell = idx & 0xFF
    sx = (cell % 32) * CELL + BORDER
    sy = (cell // 32) * CELL + BORDER
    cols = []
    for x in range(TILE):
        h = NO_SURFACE
        for y in range(TILE):
            if atlas[(sy + y) * ATLAS_W + sx + x][3] >= 128:
                h = y
                break
        cols.append(h)
    return bytes(cols)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--course", default="01-01")
    ap.add_argument("--layer", type=int, default=1)
    ap.add_argument("--area", type=int, default=1)
    ap.add_argument("--outdir", default=None)
    args = ap.parse_args()

    os.chdir(ROOT)
    outdir = args.outdir or os.path.join(ROOT, "build", "gen")
    os.makedirs(outdir, exist_ok=True)

    arc, blob = read_archive(os.path.join(STAGE_DIR, args.course + ".arc"))
    names = tileset_names(arc.get(f"course{args.area}.bin").read(blob))
    recs, _ = parse_bgdat(
        arc.get(f"course{args.area}_bgdatL{args.layer}.bin").read(blob))

    max_x = max(x + w for _, x, _, w, _ in recs)
    max_y = max(y + h for _, _, y, _, h in recs)

    objs, chk, atlases = {}, {}, {}

    def tileset(slot):
        if slot not in objs:
            tarc, tblob = read_archive(
                os.path.join(TEX_DIR, names[slot] + ".arc"))
            objs[slot] = load_objects(tarc, tblob, names[slot])
            chk[slot] = tarc.get(f"d_bgchk_{names[slot]}.bin").read(tblob)
        return objs[slot]

    def atlas(slot):
        if slot not in atlases:
            atlases[slot] = load_atlas_pixels(names[slot])
        return atlases[slot]

    canvas = [[None] * max_x for _ in range(max_y)]
    for t, x, y, w, h in recs:
        slot, objnum = slot_of(t), obj_of(t)
        if slot >= len(names):
            continue
        ol = tileset(slot)
        if objnum >= len(ol) or ol[objnum] is None:
            continue
        obj = ol[objnum]
        grid = expand_slope(obj, w, h) if is_slope(obj) else expand(obj, w, h)
        for gy, row in enumerate(grid):
            for gx, idx in enumerate(row):
                if idx is not None and 0 <= y + gy < max_y and 0 <= x + gx < max_x:
                    canvas[y + gy][x + gx] = idx

    heights = [bytes([0] * TILE)]          # id 0: flat top (unused for solids)
    height_id = {}
    out = bytearray()
    counts = [0] * 7
    for ty in range(max_y):
        for tx in range(max_x):
            idx = canvas[ty][tx]
            typ, hid = C_EMPTY, 0
            if idx is not None and (idx >> 8) < len(names):
                tileset(idx >> 8)
                entry = chk[idx >> 8][(idx & 0xFF) * 8:(idx & 0xFF) * 8 + 8]
                typ = classify(entry)
                if typ == C_QBLOCK and entry[2] & 0x20:
                    hid = entry[7] + 1     # ? block holding an item (1 + item id)
                if typ in (C_SLOPE, C_ONEWAY):
                    if idx not in height_id:
                        height_id[idx] = len(heights)
                        heights.append(surface(atlas(idx >> 8), idx))
                    hid = height_id[idx]
            counts[typ] += 1
            out += struct.pack("<BB", typ, hid)

    if len(heights) > 255:
        print("too many height profiles")
        return 1

    # --- sprites (block 7: 16-byte records, type/x/y in 16-unit tiles) and
    # the first entrance (block 6) as the spawn point; scaled to 24 px tiles.
    cdata = arc.get(f"course{args.area}.bin").read(blob)
    soff, ssize = struct.unpack_from(">II", cdata, 7 * 8)
    sprites = []
    for i in range(soff, soff + ssize - 1, 16):
        stype, sx, sy = struct.unpack_from(">HHH", cdata, i)
        if stype == 0xFFFF:
            break
        sprites.append((stype, sx * 3 // 2, sy * 3 // 2))
    eoff, _ = struct.unpack_from(">II", cdata, 6 * 8)
    ex, ey = struct.unpack_from(">HH", cdata, eoff)
    spawn_x, spawn_y = ex * 3 // 2 + 12, ey * 3 // 2
    with open(os.path.join(outdir, "bg_sprites.bin"), "wb") as f:
        for stype, sx, sy in sprites:
            f.write(struct.pack("<HHH", stype, sx, sy))

    with open(os.path.join(outdir, "bg_coll.bin"), "wb") as f:
        f.write(out)
    with open(os.path.join(outdir, "bg_heights.bin"), "wb") as f:
        f.write(b"".join(heights))
    with open(os.path.join(outdir, "coll_meta.h"), "w") as f:
        f.write("// generated by tools/mkcoll.py - do not edit\n"
                "#pragma once\n"
                f"#define COLL_MAP_W {max_x}\n"
                f"#define COLL_MAP_H {max_y}\n"
                f"#define COLL_HEIGHTS {len(heights)}\n"
                f"#define COLL_SPRITES {len(sprites)}\n"
                f"#define COLL_SPAWN_X {spawn_x}\n"
                f"#define COLL_SPAWN_Y {spawn_y}\n")
    inc = lambda n: os.path.relpath(os.path.join(outdir, n), ROOT).replace(os.sep, "/")
    with open(os.path.join(outdir, "coll.S"), "w") as f:
        f.write("// generated by tools/mkcoll.py - do not edit\n"
                "\t.section .rodata\n\t.align\t4\n"
                "\t.globl\tbg_coll\n\t.globl\tbg_coll_end\n"
                f"bg_coll:\n\t.incbin \"{inc('bg_coll.bin')}\"\nbg_coll_end:\n"
                "\t.align\t4\n\t.globl\tbg_heights\n"
                f"bg_heights:\n\t.incbin \"{inc('bg_heights.bin')}\"\n"
                "\t.align\t4\n\t.globl\tbg_sprites\n"
                f"bg_sprites:\n\t.incbin \"{inc('bg_sprites.bin')}\"\n")

    names_t = ["empty", "solid", "oneway", "slope", "coin", "qblock", "brick"]
    print(f"collision {args.course} L{args.layer}: {max_x}x{max_y}, "
          + ", ".join(f"{n}={c}" for n, c in zip(names_t, counts))
          + f", height profiles={len(heights) - 1}, sprites={len(sprites)}, spawn=({spawn_x},{spawn_y})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
