#!/usr/bin/env python3
"""
render_bg.py — expand bgdat placements through BG_unt object definitions and
render one course layer to a PNG.

Object format (from Reggie, ObjectDef.load / RenderObject / RenderStandardRow):
    BG_unt/{name}_hd.bin : 4-byte records (u16 offset, u8 width, u8 height)
    BG_unt/{name}.bin    : per object, rows of entries terminated per row 0xFE,
                           object 0xFF.  Entry = 3 bytes (ctrl, tile, extra);
                           a byte with bit 0x80 set is a 1-byte slope marker.
                           tile index = tile | ((extra & 3) << 8):
                           low 8 bits = cell in the atlas, bits 8-9 = the
                           tileset slot (Pa0/Pa1/Pa2/Pa3) the tile comes from.
    Row repeat : a row whose first tile ctrl has bit 0x02 set is a repeat row;
                 rows = before / repeat / after, middle cycled to fill height.
    Col repeat : a tile whose ctrl has bit 0x01 set repeats horizontally the
                 same way to fill width.
    Slope objects (first tile ctrl bit 0x80) follow Reggies RenderDiagonalObject:
    one section block repeated diagonally to fill the placement.

Usage:
    python3 tools/render_bg.py [--course 01-01] [--layer 1] [--outdir DIR]
"""

import argparse
import os
import struct
import sys

from u8 import read_archive
from lz11 import decompress
from texture import decode_rgb5a3, render_blocked
from course import parse_bgdat, slot_of, obj_of

try:
    from PIL import Image
except ImportError:  # pragma: no cover
    Image = None

STAGE_DIR = "extracted/files/Stage"
TEX_DIR = "extracted/files/Stage/Texture"
ATLAS_W, ATLAS_H = 1024, 256
CELL = 32
TILE = 24
BORDER = 4
SLOPE = -1  # placeholder tile marker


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
    lz = arc.get(f"{name}_tex.bin.LZ").read(blob)
    pixels = decode_rgb5a3(decompress(lz))
    return render_blocked(pixels, ATLAS_W, ATLAS_H, "row")


def load_objects(tex_arc, tex_blob, name):
    """Parse BG_unt/{name}_hd.bin + {name}.bin into [(width, height, rows)]."""
    hd = tex_arc.get(f"{name}_hd.bin").read(tex_blob)
    bf = tex_arc.get(f"{name}.bin").read(tex_blob)
    objs = []
    for i in range(len(hd) // 4):
        off, w, h = struct.unpack_from(">HBB", hd, i * 4)
        rows = []
        row = []
        i2 = off
        while i2 < len(bf):
            cb = bf[i2]
            if cb == 0xFE:
                rows.append(row)
                i2 += 1
                row = []
            elif cb == 0xFF:
                break
            elif cb & 0x80:
                row.append((cb,))
                i2 += 1
            else:
                extra = bf[i2 + 2]
                row.append((cb, bf[i2 + 1] | ((extra & 3) << 8), extra >> 2))
                i2 += 3
        objs.append((w, h, rows))
    return objs


def is_slope(obj):
    rows = obj[2]
    return bool(rows) and bool(rows[0]) and (rows[0][0][0] & 0x80) != 0


# --- diagonal (slope) objects, per Reggie's RenderDiagonalObject rules ---

def _count_tiles(row):
    return sum(1 for t in row if (t[0] & 0x80) == 0)


def _create_section(rows):
    """Slope section: drop 0x80 markers, pad rows to the widest count."""
    width = max(_count_tiles(r) for r in rows)
    section = []
    for row in rows:
        drow = [0] * width
        x = 0
        for tile in row:
            if (tile[0] & 0x80) == 0:
                drow[x] = tile
                x += 1
        section.append(drow)
    return section


def get_slope_sections(obj):
    """Split rows at every row that starts with a 0x80 marker."""
    sections, current = [], None
    for row in obj[2]:
        if row and (row[0][0] & 0x80) != 0:
            if current is not None:
                sections.append(_create_section(current))
            current = []
        current.append(row)
    if current is not None:
        sections.append(_create_section(current))
    if len(sections) == 1:
        return sections[0], None
    return sections[0], sections[1]


def _put_object_array(dest, xo, yo, block, width, height):
    for y in range(yo, yo + len(block)):
        if y < 0 or y >= height:
            continue
        drow = dest[y]
        srow = block[y - yo]
        for x in range(xo, xo + len(srow)):
            if x < 0 or x >= width:
                continue
            tile = srow[x - xo]
            drow[x] = tile[1] if isinstance(tile, tuple) else -1


def expand_slope(obj, width, height):
    """Diagonal object: one section block repeated to fill the placement."""
    rows = obj[2]
    dest = [[-1] * width for _ in range(height)]
    main, sub = get_slope_sections(obj)
    cbyte = rows[0][0][0]
    go_left = (cbyte & 1) != 0
    go_down = (cbyte & 2) != 0

    # how many section repeats fit in each direction
    draw_amount = min(height // len(main), width // len(main[0]))

    if not go_left and not go_down:      # SW => NE, start bottom-left
        x, y = 0, height - len(main) - (0 if sub is None else len(sub))
        xi, yi = len(main[0]), -len(main)
    elif go_left and not go_down:        # SE => NW, start top-left
        x, y = 0, 0
        xi, yi = len(main[0]), len(main)
    elif not go_left and go_down:        # NW => SE, start top-left
        x, y = 0, (0 if sub is None else len(sub))
        xi, yi = len(main[0]), len(main)
    else:                                # SW => NE, start bottom-left
        x, y = 0, height - len(main)
        xi, yi = len(main[0]), -len(main)

    for _ in range(draw_amount):
        _put_object_array(dest, x, y, main, width, height)
        if sub is not None:
            xb = x + (len(main[0]) - len(sub[0]) if go_left else 0)
            if go_down:
                _put_object_array(dest, xb, y - len(main), sub, width, height)
            else:
                _put_object_array(dest, xb, y + len(main), sub, width, height)
        x += xi
        y += yi
    return [[None if v == -1 else v for v in row] for row in dest]


def expand(obj, width, height):
    """Expand an object definition into a width x height grid of tile indices."""
    rows = obj[2]
    if not rows or not rows[0]:
        return [[None] * width for _ in range(height)]

    repeat_found = False
    before, in_rep, after = [], [], []
    for row in rows:
        if not row:
            continue
        if (row[0][0] & 2) != 0:
            repeat_found = True
            in_rep.append(row)
        elif repeat_found:
            after.append(row)
        else:
            before.append(row)

    bc, ic, ac = len(before), len(in_rep), len(after)
    grid = [[None] * width for _ in range(height)]
    if ic == 0:
        if bc == 0:
            return grid
        for y in range(height):
            fill_row(grid[y], before[y % bc], width)
    else:
        after_threshold = height - ac - 1
        for y in range(height):
            if y < bc:
                fill_row(grid[y], before[y], width)
            elif y > after_threshold:
                fill_row(grid[y], after[y - height + ac], width)
            else:
                fill_row(grid[y], in_rep[(y - bc) % ic], width)
    return grid


def fill_row(dest, row, width):
    """Expand one row horizontally (col repeat rules), writing into dest."""
    repeat_found = False
    before, in_rep, after = [], [], []
    for tile in row:
        if (tile[0] & 1) != 0:
            repeat_found = True
            in_rep.append(tile)
        elif repeat_found:
            after.append(tile)
        else:
            before.append(tile)
    bc, ic, ac = len(before), len(in_rep), len(after)
    if bc + ic + ac == 0:
        return
    if ic == 0:
        for x in range(width):
            dest[x] = before[x % bc][1]
    else:
        after_threshold = width - ac - 1
        for x in range(width):
            if x < bc:
                dest[x] = before[x][1]
            elif x > after_threshold:
                dest[x] = after[x - width + ac][1]
            else:
                dest[x] = in_rep[(x - bc) % ic][1]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--course", default="01-01")
    ap.add_argument("--layer", type=int, default=1)
    ap.add_argument("--area", type=int, default=1)
    ap.add_argument("--outdir", default=None)
    args = ap.parse_args()

    outdir = args.outdir or os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        "..", "scratch")
    os.makedirs(outdir, exist_ok=True)

    course_path = os.path.join(STAGE_DIR, args.course + ".arc")
    arc, blob = read_archive(course_path)
    names = tileset_names(arc.get(f"course{args.area}.bin").read(blob))
    print("tileset names:", names)

    fname = f"course{args.area}_bgdatL{args.layer}.bin"
    node = arc.get(fname)
    if node is None:
        print(f"no {fname}")
        return 1
    recs, term = parse_bgdat(node.read(blob))
    print(f"{fname}: {len(recs)} records, terminated={term}")

    # atlas cache: slot id -> PIL image (only atlases actually referenced)
    atlases = {}
    obj_cache = {}

    def get_atlas(slot):
        if slot not in atlases:
            if slot >= len(names):
                atlases[slot] = None
            else:
                atlases[slot] = load_atlas(names[slot])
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

    # first pass: extents
    max_x = max_y = 0
    for t, x, y, w, h in recs:
        max_x = max(max_x, x + w)
        max_y = max(max_y, y + h)
    print(f"layer extent: {max_x} x {max_y} tiles")

    canvas = Image.new("RGBA", (max_x * TILE, max_y * TILE), (0, 0, 0, 0))
    n_slope = n_missing = n_empty = 0
    tile_min, tile_max = 0x7FFF, 0

    for t, x, y, w, h in recs:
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
                tile_min = min(tile_min, idx)
                tile_max = max(tile_max, idx)
                atlas = get_atlas(idx >> 8)
                cell = idx & 0xFF
                if atlas is None:
                    n_missing += 1
                    continue
                crop = atlas.crop(((cell % 32) * CELL + BORDER,
                                   (cell // 32) * CELL + BORDER,
                                   (cell % 32) * CELL + BORDER + TILE,
                                   (cell // 32) * CELL + BORDER + TILE))
                canvas.paste(crop, ((x + gx) * TILE, (y + gy) * TILE))
        if not placed:
            n_empty += 1

    out = os.path.join(outdir, f"{args.course}_L{args.layer}_obj.png")
    canvas.save(out)
    print(f"slopes={n_slope} missing={n_missing} "
          f"empty={n_empty} tile idx range={tile_min:#06x}..{tile_max:#06x}")
    print(f"wrote {out} ({canvas.width}x{canvas.height})")
    return 0


if __name__ == "__main__":
    sys.exit(main())