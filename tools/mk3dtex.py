#!/usr/bin/env python3
"""
mk3dtex.py — pack the tiles used by a course layer into a power-of-two
3DS texture sheet plus a u16 tilemap, for the citro2d renderer.

Expands every bgdat placement (standard objects and slope objects) through
the BG_unt object definitions into a full layer tilemap, collects the
distinct tile indices, crops each 24x24 tile out of its tileset atlas and
packs them into a power-of-two sheet of 32x32 cells (RGBA). PICA200 textures
must be power-of-two per dimension (8..1024), so the sheet dims are rounded
up to the next power of two.

Pure stdlib (no Pillow): decodes RGB5A3 + untiles itself and writes the PNG
with zlib, so it runs on any python3.

Writes under --outdir (default build/gen, which is gitignored):
    bg_sheet.png  packed RGBA sheet (power-of-two, 32px cells)
    bg.t3s        tex3ds input listing the sheet
    bg.map        u16 LE tilemap: sheet cell index per tile, 0xFFFF empty
    bg_meta.h     sheet/map geometry constants
    assets.S      .incbin wrappers for bg.t3x + bg.map

Then convert the sheet with devkitPro's tex3ds (done by the Makefile):
    tex3ds -o bg.t3x bg.t3s

Usage:
    python3 tools/mk3dtex.py [--course 01-01] [--layer 1] [--outdir DIR]
"""

import argparse
import math
import os
import struct
import sys
import zlib

from u8 import read_archive
from lz11 import decompress
from texture import decode_rgb5a3
from course import parse_bgdat, slot_of, obj_of
from render_bg import (tileset_names, load_objects, is_slope, expand,
                      expand_slope, STAGE_DIR, TEX_DIR, CELL, TILE, BORDER,
                      ATLAS_W, ATLAS_H)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EMPTY = 0xFFFF


def untile_row(pixels, w, h):
    """Untile 4x4-pixel blocks (row-major within a block) into a row-major
    list of (r,g,b,a), same layout as texture.render_blocked but without PIL."""
    bw = w // 4
    out = [None] * (w * h)
    for by in range(h // 4):
        for bx in range(bw):
            base = (by * bw + bx) * 16
            for ty in range(4):
                row = (by * 4 + ty) * w + bx * 4
                for tx in range(4):
                    out[row + tx] = pixels[base + ty * 4 + tx]
    return out


def load_atlas_pixels(name):
    """Decompress + untile a tileset texture into a 1024x256 RGBA pixel list."""
    arc, blob = read_archive(os.path.join(TEX_DIR, name + ".arc"))
    lz = arc.get(f"{name}_tex.bin.LZ").read(blob)
    pixels = decode_rgb5a3(decompress(lz))
    return untile_row(pixels, ATLAS_W, ATLAS_H)


# Pa1 bush and flower tiles: the atlas stores them on an opaque dark
# background (it is not drawn in-game), so key it out.
BUSH_TILES = set(range(0x1A0, 0x1A5)) | set(range(0x1B0, 0x1B5)) | \
    set(range(0x1C0, 0x1C5))


def key_background(tile):
    """Flood-fill from the tile edges over the background colour (the colour
    of the corner pixels, small tolerance) and make it transparent."""
    def close(a, b):
        return all(abs(a[k] - b[k]) <= 24 for k in range(3))
    edge = [tile[y * TILE + x] for y in range(TILE) for x in range(TILE)
            if x in (0, TILE - 1) or y in (0, TILE - 1)]
    # the background is the most common opaque edge colour (quantised)
    from collections import Counter
    q = Counter(tuple(c // 16 for c in px[:3]) for px in edge if px[3])
    if not q:
        return
    bgs = [tuple(c * 16 + 8 for c in q.most_common(1)[0][0])]
    seen = set()
    stack = []
    for y in range(TILE):
        for x in (0, TILE - 1):
            stack.append(y * TILE + x)
    for x in range(TILE):
        for y in (0, TILE - 1):
            stack.append(y * TILE + x)
    while stack:
        i = stack.pop()
        if i in seen:
            continue
        seen.add(i)
        px = tile[i]
        if px[3] == 0 or not any(close(px, b) for b in bgs):
            continue
        tile[i] = [0, 0, 0, 0]
        x, y = i % TILE, i // TILE
        if x > 0: stack.append(i - 1)
        if x < TILE - 1: stack.append(i + 1)
        if y > 0: stack.append(i - TILE)
        if y < TILE - 1: stack.append(i + TILE)


def write_png(path, w, h, rgba):
    """Write an RGBA PNG with zlib (no Pillow)."""
    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    raw = b"".join(b"\x00" + rgba[y * w * 4:(y + 1) * w * 4]
                   for y in range(h))
    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 9)) +
           chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)


def pow2_ceil(v):
    p = 8
    while p < v:
        p *= 2
    return min(p, 1024)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--course", default="01-01")
    ap.add_argument("--layer", type=int, default=1)
    ap.add_argument("--area", type=int, default=1)
    ap.add_argument("--outdir", default=None)
    args = ap.parse_args()

    os.chdir(ROOT)  # STAGE_DIR/TEX_DIR are repo-relative
    outdir = args.outdir or os.path.join(ROOT, "build", "gen")
    os.makedirs(outdir, exist_ok=True)

    # --- expand the layer tilemap, same placement rules as render_bg.py ---
    course_path = os.path.join(STAGE_DIR, args.course + ".arc")
    arc, blob = read_archive(course_path)
    names = tileset_names(arc.get(f"course{args.area}.bin").read(blob))

    fname = f"course{args.area}_bgdatL{args.layer}.bin"
    node = arc.get(fname)
    if node is None:
        print(f"no {fname}")
        return 1
    recs, term = parse_bgdat(node.read(blob))

    max_x = max_y = 0
    for t, x, y, w, h in recs:
        max_x = max(max_x, x + w)
        max_y = max(max_y, y + h)

    atlases = {}
    obj_cache = {}

    def get_atlas(slot):
        if slot not in atlases:
            atlases[slot] = (load_atlas_pixels(names[slot])
                             if slot < len(names) else None)
        return atlases[slot]

    def get_objs(slot):
        if slot not in obj_cache:
            if slot >= len(names):
                obj_cache[slot] = None
            else:
                tarc, tblob = read_archive(
                    os.path.join(TEX_DIR, names[slot] + ".arc"))
                obj_cache[slot] = load_objects(tarc, tblob, names[slot])
        return obj_cache[slot]

    n_slope = n_missing = n_empty = 0

    def build_canvas(layer_recs):
        nonlocal n_slope, n_missing, n_empty
        cv = [[None] * max_x for _ in range(max_y)]
        for t, x, y, w, h in layer_recs:
            slot, objnum = slot_of(t), obj_of(t)
            objs = get_objs(slot)
            if objs is None or objnum >= len(objs) or objs[objnum] is None:
                n_missing += 1
                continue
            obj = objs[objnum]
            if is_slope(obj):
                n_slope += 1
                grid = expand_slope(obj, w, h)
            else:
                grid = expand(obj, w, h)
            placed = False
            for gy, row in enumerate(grid):
                for gx, idx in enumerate(row):
                    if idx is None:
                        continue
                    placed = True
                    if get_atlas(idx >> 8) is None:
                        n_missing += 1
                        continue
                    if 0 <= y + gy < max_y and 0 <= x + gx < max_x:
                        cv[y + gy][x + gx] = idx
            if not placed:
                n_empty += 1
        return cv

    canvas = build_canvas(recs)
    # the other layers share the main layer's extent: layer 2 is drawn
    # behind the main layer, layer 0 in front of everything
    extra = {}
    for L in (0, 2):
        if L == args.layer:
            continue
        nd = arc.get(f"course{args.area}_bgdatL{L}.bin")
        if nd is not None:
            extra[L] = build_canvas(parse_bgdat(nd.read(blob))[0])

    # Pa0 cells 0x03-0x0D are ? blocks that hold items; in-game they show the
    # same animated ? block as 0x31 (their atlas cells are blank)
    for cv in [canvas] + list(extra.values()):
        for row in cv:
            for i, idx in enumerate(row):
                if idx is not None and 0x003 <= idx <= 0x00D:
                    row[i] = 0x031

    used = sorted({idx for cv in [canvas] + list(extra.values())
                   for row in cv for idx in row if idx is not None})
    if not used:
        print("no tiles used — nothing to pack")
        return 1
    # the empty "used" block (Pa0 0x32) replaces a ? block once it is hit
    if names and 0x031 in used and 0x032 not in used:
        used = sorted(set(used) | {0x032})

    # --- animated Pa0 tiles: in-game these cells are redrawn each frame from
    # strips of 32x32 frames (RGB5A3, 4x4 blocks), 24x24 tile at +4,+4 ---
    anim_defs = [("HATENA", 0x031, "hatena_anime.bin", 4),   # ? block
                 ("BLOCK", 0x030, "block_anime.bin", 8),      # brick shine
                 ("TUKA", 0x03D, "tuka_coin_anime.bin", 6)]   # coin outline
    anims = []   # (name, base idx, [frame pixel lists], game frames per step)
    if names and any(idx in used for _, idx, _, _ in anim_defs):
        parc, pblob = read_archive(os.path.join(TEX_DIR, names[0] + ".arc"))
        for name, base, fname, speed in anim_defs:
            node = parc.get(fname)
            if base not in used or node is None:
                continue
            px = decode_rgb5a3(node.read(pblob))
            h = len(px) // 32
            img = untile_row(px, 32, h)
            frames = []
            for f in range(h // 32):
                frames.append([list(img[(f * 32 + BORDER + y) * 32 + BORDER + x])
                               for y in range(TILE) for x in range(TILE)])
            anims.append((name, base, frames, speed))

    # --- pack into a power-of-two sheet of 32x32 cells ---
    n_used = len(used)
    n = n_used + sum(len(a[2]) for a in anims)
    cols = math.ceil(math.sqrt(n))
    rows = math.ceil(n / cols)
    sheet_w = pow2_ceil(cols * CELL)
    sheet_h = pow2_ceil(rows * CELL)
    if cols * CELL > 1024 or rows * CELL > 1024:
        print(f"sheet too big: {cols * CELL}x{rows * CELL} > 1024")
        return 1

    cell_of = {idx: i for i, idx in enumerate(used)}
    sheet = bytearray(sheet_w * sheet_h * 4)  # transparent zeros
    keyed = set()
    for i, idx in enumerate(used):
        atlas = get_atlas(idx >> 8)
        cell = idx & 0xFF
        sx = (cell % 32) * CELL + BORDER
        sy = (cell // 32) * CELL + BORDER
        dx = (i % cols) * CELL
        dy = (i // cols) * CELL
        tile = [list(atlas[(sy + py) * ATLAS_W + sx + px])
                for py in range(TILE) for px in range(TILE)]
        if idx in BUSH_TILES:
            key_background(tile)
            keyed.add(i)
        for py in range(TILE):
            dst_row = (dy + py) * sheet_w + dx
            for px in range(TILE):
                sheet[(dst_row + px) * 4:
                      (dst_row + px) * 4 + 4] = bytes(tile[py * TILE + px])

    # animation frames go after the static tiles
    anim_first = {}
    i = n_used
    for name, base, frames, speed in anims:
        anim_first[name] = i
        for tile in frames:
            dx = (i % cols) * CELL
            dy = (i // cols) * CELL
            for py in range(TILE):
                dst_row = (dy + py) * sheet_w + dx
                for px in range(TILE):
                    sheet[(dst_row + px) * 4:
                          (dst_row + px) * 4 + 4] = bytes(tile[py * TILE + px])
            i += 1

    # verify: per cell, opaque pixel count must match the source crop
    bad = 0
    for i in range(n_used):
        if i in keyed:
            continue
        dx = (i % cols) * CELL
        dy = (i // cols) * CELL
        dst_opaque = sum(1 for py in range(TILE) for px in range(TILE)
                        if sheet[((dy + py) * sheet_w + dx + px) * 4 + 3])
        idx = used[i]
        atlas = get_atlas(idx >> 8)
        sx = (idx & 0xFF) % 32 * CELL + BORDER
        sy = (idx & 0xFF) // 32 * CELL + BORDER
        src_opaque = sum(1 for py in range(TILE) for px in range(TILE)
                         if atlas[(sy + py) * ATLAS_W + sx + px][3])
        if dst_opaque != src_opaque:
            bad += 1
    if bad:
        print(f"VERIFY FAIL: {bad} cells differ from source crops")
        return 1

    # --- tilemap ---
    tilemap = bytearray()
    n_solid = 0
    for ty in range(max_y):
        for tx in range(max_x):
            idx = canvas[ty][tx]
            if idx is None:
                tilemap += struct.pack("<H", EMPTY)
            else:
                tilemap += struct.pack("<H", cell_of[idx])
                n_solid += 1

    # --- outputs ---
    sheet_png = os.path.join(outdir, "bg_sheet.png")
    write_png(sheet_png, sheet_w, sheet_h, bytes(sheet))

    t3s = os.path.join(outdir, "bg.t3s")
    with open(t3s, "w") as f:
        f.write(os.path.abspath(sheet_png) + "\n")

    map_path = os.path.join(outdir, "bg.map")
    with open(map_path, "wb") as f:
        f.write(tilemap)
    for L in (0, 2):
        tm = bytearray()
        cv = extra.get(L)
        for ty in range(max_y):
            for tx in range(max_x):
                idx = cv[ty][tx] if cv is not None else None
                tm += struct.pack("<H", EMPTY if idx is None else cell_of[idx])
        with open(os.path.join(outdir, f"bg_l{L}.map"), "wb") as f:
            f.write(tm)

    meta = os.path.join(outdir, "bg_meta.h")
    with open(meta, "w") as f:
        f.write("// generated by tools/mk3dtex.py — do not edit\n"
                "#pragma once\n"
                f"#define BG_SHEET_W {sheet_w}\n"
                f"#define BG_SHEET_H {sheet_h}\n"
                f"#define BG_SHEET_COLS {cols}\n"
                f"#define BG_SHEET_ROWS {rows}\n"
                f"#define BG_CELL_PX {CELL}\n"
                f"#define BG_TILE_PX {TILE}\n"
                f"#define BG_MAP_W {max_x}\n"
                f"#define BG_MAP_H {max_y}\n")
        if 0x032 in cell_of:
            f.write(f"#define BG_USED_BLOCK_CELL {cell_of[0x032]}\n")
        # animated cells: when the map shows BASE, draw FIRST + step
        for name, base, frames, speed in anims:
            f.write(f"#define ANIM_{name}_BASE {cell_of[base]}\n"
                    f"#define ANIM_{name}_FIRST {anim_first[name]}\n"
                    f"#define ANIM_{name}_FRAMES {len(frames)}\n"
                    f"#define ANIM_{name}_SPEED {speed}\n")

    assets = os.path.join(outdir, "assets.S")
    # .incbin resolves against the assembler's cwd (the repo root under
    # make), not the .S file's directory — emit repo-relative paths.
    t3x_inc = os.path.relpath(os.path.join(outdir, "bg.t3x"), ROOT).replace(os.sep, "/")
    map_inc = os.path.relpath(os.path.join(outdir, "bg.map"), ROOT).replace(os.sep, "/")
    with open(assets, "w") as f:
        f.write("// generated by tools/mk3dtex.py — do not edit\n"
                "\t.section .rodata\n"
                "\t.align\t4\n"
                "\t.globl\tbg_t3x\n"
                "\t.globl\tbg_t3x_end\n"
                "bg_t3x:\n"
                f"\t.incbin \"{t3x_inc}\"\n"
                "bg_t3x_end:\n"
                "\t.align\t4\n"
                "\t.globl\tbg_map\n"
                "\t.globl\tbg_map_end\n"
                "bg_map:\n"
                f"\t.incbin \"{map_inc}\"\n"
                "bg_map_end:\n"
                "\t.align\t4\n\t.globl\tbg_map_l0\n"
                f"bg_map_l0:\n\t.incbin \"{map_inc[:-6]}bg_l0.map\"\n"
                "\t.align\t4\n\t.globl\tbg_map_l2\n"
                f"bg_map_l2:\n\t.incbin \"{map_inc[:-6]}bg_l2.map\"\n")

    print(f"layer {args.course} L{args.layer}: extent {max_x}x{max_y} tiles, "
          f"{len(recs)} records, terminated={term}")
    print(f"slopes={n_slope} missing={n_missing} empty={n_empty}")
    print(f"used tiles={n} -> sheet {sheet_w}x{sheet_h} "
          f"({cols}x{rows} cells of {CELL}px)")
    print(f"map solid cells={n_solid}/{max_x * max_y}")
    print(f"wrote {sheet_png}, {t3s}, {map_path}, {meta}, {assets}")
    print(f"next: tex3ds -o {os.path.join(outdir, 'bg.t3x')} {sheet_png}")
    return 0


if __name__ == "__main__":
    sys.exit(main())