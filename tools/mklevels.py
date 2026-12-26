#!/usr/bin/env python3
"""
mklevels.py - convert every course area on the disc into a level package
the 3DS build loads from romfs at runtime.

For each Stage/NN-NN.arc and each courseN.bin in it, writes under
--outdir (default build/romfs/lv, gitignored - derived from the game):

    <course>-<area>.png   (in --pngdir) tile sheet: the 24x24 tiles this area uses, packed
                          without borders into a power-of-two RGBA sheet,
                          animated tile frames after them
                          (the Makefile converts it to <course>-<area>.t3x)
    <course>-<area>.lvl   everything else, little endian (see source/level.h)
and index.txt listing every package, for the level select.

Placement rules are the same as render_bg.py / mk3dtex.py / mkcoll.py
(BG_unt objects incl. slopes, later placements overwrite earlier ones),
collision comes from each tileset's d_bgchk table, as in mkcoll.py.

Usage:
    python3 tools/mklevels.py [--only 01-01] [--outdir DIR] [--force]
"""

import argparse
import math
from concurrent.futures import ProcessPoolExecutor
import os
import re
import struct
import sys

import numpy as np

from u8 import read_archive
from lz11 import decompress
from host import patiently, workers
import rails
import arealight
import lightmaps
from course import parse_bgdat, slot_of, obj_of, zone_backgrounds, zone_themes, read_fog, layer_fog, shown_model
from render_bg import (tileset_names, load_objects, is_slope, expand,
                       expand_slope, STAGE_DIR, TEX_DIR, CELL, TILE, BORDER,
                       ATLAS_W, ATLAS_H)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EMPTY = 0xFFFF
MAGIC = b"NLV6"
FOG = None                     # what read_fog found, once per process

# collision types (keep in sync with source/player.h)
C_EMPTY, C_SOLID, C_ONEWAY, C_SLOPE, C_COIN, C_QBLOCK, C_BRICK, C_HARD, C_SPIKE, C_FENCE, C_RAIL = range(11)
NO_SURFACE = 24

# bush/flower tiles of the grassland tilesets (Pa1_nohara and its relatives) sit
# on an opaque dark grey background in the atlas
BUSH_TILES = set(range(0x1A0, 0x1A5)) | set(range(0x1B0, 0x1B5)) | \
    set(range(0x1C0, 0x1C5))

# animated Pa0 cells: (name, cell, file, game frames per step)
ANIMS = [("HATENA", 0x031, "hatena_anime.bin", 4),
         ("BLOCK", 0x030, "block_anime.bin", 8),
         ("TUKA", 0x03D, "tuka_coin_anime.bin", 6)]


# ---------------------------------------------------------------- textures

def rgb5a3_np(data):
    v = np.frombuffer(data, dtype=">u2").astype(np.uint32)
    opaque = (v & 0x8000) != 0
    r5, g5, b5 = (v >> 10) & 31, (v >> 5) & 31, v & 31
    a3, r4, g4, b4 = (v >> 12) & 7, (v >> 8) & 15, (v >> 4) & 15, v & 15
    r = np.where(opaque, (r5 << 3) | (r5 >> 2), (r4 << 4) | r4)
    g = np.where(opaque, (g5 << 3) | (g5 >> 2), (g4 << 4) | g4)
    b = np.where(opaque, (b5 << 3) | (b5 >> 2), (b4 << 4) | b4)
    a = np.where(opaque, 255, (a3 << 5) | (a3 << 2) | (a3 >> 1))
    return np.stack([r, g, b, a], -1).astype(np.uint8)


def untile(px, w, h):
    """4x4 GX blocks, row-major inside a block -> (h, w, 4)."""
    return (px.reshape(h // 4, w // 4, 4, 4, 4)
              .transpose(0, 2, 1, 3, 4).reshape(h, w, 4))


class Tileset:
    def __init__(self, name):
        self.name = name
        arc, blob = read_archive(os.path.join(TEX_DIR, name + ".arc"))
        self.arc, self.blob = arc, blob
        lz = arc.get(f"{name}_tex.bin.LZ").read(blob)
        self.atlas = untile(rgb5a3_np(decompress(lz)), ATLAS_W, ATLAS_H)
        self.objs = load_objects(arc, blob, name)
        node = arc.get(f"d_bgchk_{name}.bin")
        self.chk = node.read(blob) if node else bytes(256 * 8)

    def tile(self, cell):
        sx = (cell % 32) * CELL + BORDER
        sy = (cell // 32) * CELL + BORDER
        return self.atlas[sy:sy + TILE, sx:sx + TILE].copy()

    def anim_frames(self, fname):
        node = self.arc.get(fname)
        if node is None:
            return None
        px = rgb5a3_np(node.read(self.blob))
        h = len(px) // 32
        img = untile(px, 32, h)
        return [img[f * 32 + BORDER:f * 32 + BORDER + TILE, BORDER:BORDER + TILE]
                for f in range(h // 32)]


_tilesets = {}


def get_tileset(name):
    if name not in _tilesets:
        try:
            _tilesets[name] = Tileset(name)
        except Exception as e:      # missing or unreadable tileset
            print(f"  tileset {name}: {e}")
            _tilesets[name] = None
    return _tilesets[name]


def key_bush(tile):
    """Clear the dark grey backing of a bush/flower tile, in place. Only for the
    grassland tilesets: elsewhere these cells are brickwork with grey in it."""
    if (tile[..., 3] < 255).any():
        return
    for _ in range(3):          # the backing can have a second shade at one edge
        edge = np.concatenate([tile[0], tile[-1], tile[:, 0], tile[:, -1]])
        rgb = edge[edge[:, 3] > 0][:, :3].astype(int)
        grey = (np.ptp(rgb, axis=1) <= 20) & (rgb.max(1) <= 130) if len(rgb) else np.zeros(0, bool)
        if grey.sum() < 6:
            return
        key_background(tile, rgb[grey])


def key_background(tile, among=None):
    """Flood-fill the most common edge colour (of the given edge pixels) from
    the edges to transparent."""
    from collections import Counter
    edge = np.concatenate([tile[0], tile[-1], tile[:, 0], tile[:, -1]])
    if among is None:
        among = [px[:3] for px in edge if px[3]]
    q = Counter(tuple(int(c) // 16 for c in px) for px in among)
    if not q:
        return
    bg = np.array([c * 16 + 8 for c in q.most_common(1)[0][0]])
    close = (np.abs(tile[..., :3].astype(int) - bg).max(-1) <= 24) & (tile[..., 3] > 0)
    seen = np.zeros(close.shape, bool)
    stack = [(y, x) for y in range(TILE) for x in (0, TILE - 1)] + \
            [(y, x) for x in range(TILE) for y in (0, TILE - 1)]
    while stack:
        y, x = stack.pop()
        if not (0 <= y < TILE and 0 <= x < TILE) or seen[y, x] or not close[y, x]:
            continue
        seen[y, x] = True
        tile[y, x] = 0
        stack += [(y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)]


# Floor slopes: how far below the top of the tile they are at its left and right edge,
# by the entry's last byte (Pa0_jyotyu draws one of each).
SLOPES = {0: (24, 0), 1: (0, 24), 2: (24, 12), 3: (12, 0), 4: (0, 12), 5: (12, 24), 10: (0, 0),
          11: (24, 18), 12: (18, 12), 13: (12, 6), 14: (6, 0), 15: (0, 6), 16: (6, 12), 17: (12, 18), 18: (18, 24)}


def surface(entry):
    """How far down the floor is in each column of a slope tile."""
    a, b = SLOPES.get(entry[7], (0, 0))
    return bytes(min(TILE - 1, int(a + (b - a) * (x + 0.5) / TILE)) for x in range(TILE))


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


def pow2(v):
    p = 8
    while p < v:
        p *= 2
    return p


# ---------------------------------------------------------------- backgrounds

BG_SCALE = 0.55         # background model units -> screen pixels
_bg_done = set()


def render_bg_layer(kind, bid, pngdir):
    """Render Object/<kind>_XXXX.arc (a flat 3D model) front-on into
    <kind>_XXXX.png, once per id. Tiled horizontally in game."""
    name = f"{kind}_{bid:04X}"
    if name in _bg_done:
        return
    _bg_done.add(name)
    out = os.path.join(pngdir, name + ".png")
    if os.path.exists(out) and os.path.getmtime(out) > os.path.getmtime(__file__):
        return
    path = os.path.join("extracted/files/Object", name + ".arc")
    if not os.path.exists(path):
        return
    try:
        from brres import Brres, Model
        from render import TexCache, render
        from PIL import Image
        arc, blob = read_archive(path)
        br = Brres(arc.get(name + ".brres").read(blob))
        m = Model(br, name)
        tris = list(m.triangles(m.world_mats()))
        P = np.array([v[0][:2] for _, vs, _ in tris for v in vs])
        lo, hi = P.min(0), P.max(0)
        w = int((hi[0] - lo[0]) * BG_SCALE)
        h = int((hi[1] - lo[1]) * BG_SCALE)
        if w < 8 or h < 8 or w > 1024 or h > 1024:
            return
        img = render([(tris, m.mat_tex, None, m.mat_wrap)], TexCache([br], lift_grey=True), (w, h), BG_SCALE,
                     ((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2), light=False)
        # a layer that comes out as plain white is tinted by the game's
        # shader (fog / cloud layers): leave it out instead of a white wall
        rgb = img[..., :3][img[..., 3] > 0]
        if len(rgb) and rgb.mean() > 232 and rgb.std() < 18:
            print(f"  background {name}: plain white, skipped")
            if os.path.exists(out):
                patiently(lambda: os.replace(out, out + ".skipped"))
            return
        Image.fromarray(img).save(out)
        print(f"  background {name}: {w}x{h}")
    except Exception as e:
        print(f"  background {name}: {e}")


HILLS = [("hill_S", "circle_ground", "circle_ground_S"),
         ("hill_M", "circle_ground", "circle_ground_M"),
         ("hill_L", "circle_ground", "circle_ground_L"),
         ("hill_D", "circle_ground_holeD", "circle_ground_holeD"),
         ("hill_D8", "circle_ground_holeD8", "circle_ground_holeD8"),
         # the volcano and underground tilesets have their own (HILL_THEMES)
         ("hill_S_koopa", "circle_ground_koopa", "circle_ground_koopa_S"),
         ("hill_M_koopa", "circle_ground_koopa", "circle_ground_koopa_M"),
         ("hill_L_koopa", "circle_ground_koopa", "circle_ground_koopa_L"),
         ("hill_L_chika", "circle_ground_chika", "circle_ground_chika"),
         ("hill_D_chika", "circle_ground_holeD_chika", "circle_ground_holeD_chika")]
# by the course's main tileset; the numbers are Level.theme in source/level.h
HILL_THEMES = {"Pa1_koopa_out": 1, "Pa1_chika": 2}
HILL_PX = 1024          # rolling hill textures: the big ones fill the screen several times over
HILL_PX_S = 512         # the small one is never drawn larger than this
HILL_EDGE = 4           # clear pixels around the hill, or its picture's edge shows as a line


def render_hills(pngdir):
    """Rolling hill models (sprites 212/355/360), drawn rotated in game."""
    from brres import Brres, Model
    from render import TexCache, render
    from PIL import Image
    for out, arcname, model in HILLS:
        path = os.path.join(pngdir, out + ".png")
        px = HILL_PX_S if out.startswith("hill_S") else HILL_PX
        if os.path.exists(path) and os.path.getmtime(path) > os.path.getmtime(__file__):
            continue
        try:
            arc, blob = read_archive(os.path.join("extracted/files/Object", arcname + ".arc"))
            br = Brres(arc.get(arcname + ".brres").read(blob))
            m = Model(br, model)
            tris = list(m.triangles(m.world_mats()))
            P = np.array([v[0][:2] for _, vs, _ in tris for v in vs])
            r = float(np.abs(P).max())
            img = render([(tris, m.mat_tex, None, m.mat_wrap)], TexCache([br]), (px, px),
                         (px - 2 * HILL_EDGE) / (2 * r), (0.0, 0.0), light=False)
            Image.fromarray(img).save(path)
            print(f"  {out}: radius {r:.0f}")
        except Exception as e:
            print(f"  {out}: {e}")


def render_goal(pngdir):
    """Goal pole (on its base block) and the little fort behind it."""
    from brres import Brres, Model
    from render import TexCache, render
    from PIL import Image
    pole_out = os.path.join(pngdir, "goal_pole.png")
    fort_out = os.path.join(pngdir, "goal_fort.png")
    if all(os.path.exists(f) and os.path.getmtime(f) > os.path.getmtime(__file__)
           for f in (pole_out, fort_out)):
        return
    try:
        arc, blob = read_archive("extracted/files/Object/goal_set.arc")
        br = Brres(arc.get("goal_set.brres").read(blob))
        tc = TexCache([br])

        def shot(name):
            m = Model(br, name)
            # (the snow overlay is only shown in the snow world)
            tris = [t for t in m.triangles(m.world_mats()) if "snow" not in t[0]]
            P = np.array([v[0][:2] for _, vs, _ in tris for v in vs])
            lo, hi = P.min(0), P.max(0)
            w, h = int((hi[0] - lo[0]) * 1.5) + 2, int((hi[1] - lo[1]) * 1.5) + 2
            img = render([(tris, m.mat_tex, m.mat_alpha, m.mat_wrap)], tc, (w, h), 1.5,
                         ((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2), light=True)
            return Image.fromarray(img)
        pole, base = shot("goal_flag"), shot("baseA")
        W = max(pole.size[0], base.size[0])
        im = Image.new("RGBA", (W, pole.size[1] + base.size[1]), (0, 0, 0, 0))
        im.alpha_composite(pole, ((W - pole.size[0]) // 2, 0))
        im.alpha_composite(base, ((W - base.size[0]) // 2, pole.size[1]))
        im.save(pole_out)
        shot("toride_std").save(fort_out)
        print("  goal pole and fort")
    except Exception as e:
        print(f"  goal: {e}")


# ---------------------------------------------------------------- one area

def blocks(d):
    return [struct.unpack_from(">II", d, i * 8) for i in range(14)]


# Tiles of Pa0_jyotyu for sprite 191's kinds 0-4 (table at 0x809f91b8 in the game,
# looked up through 0x802ef9b8); None: nothing.
EVENT_TILES = (0x037, 0x030, None, 0x034, 0x033)
CHUNKS = (0x040, 0x041, 0x042)      # what a brick breaks into


def build_area(arc, blob, course, area, outdir, pngdir):
    cdata = arc.get(f"course{area}.bin").read(blob)
    blk = blocks(cdata)
    names = tileset_names(cdata)
    sets = [get_tileset(n) if n else None for n in names]

    layers = {}
    for L in (0, 1, 2):
        node = arc.get(f"course{area}_bgdatL{L}.bin")
        recs = parse_bgdat(node.read(blob))[0] if node else []
        # a few courses hold junk placements far outside the course
        layers[L] = [r for r in recs if r[1] + r[3] < 4096 and r[2] + r[4] < 1024]
    recs_all = [r for L in layers for r in layers[L]]
    if not recs_all:
        return None
    W = max(x + w for _, x, _, w, _ in recs_all)
    H = max(y + h for _, _, y, _, h in recs_all)

    items = np.zeros((H, W), np.uint8)      # what the ? blocks and bricks of the main layer hold

    def canvas(recs, main=False):
        cv = np.full((H, W), -1, np.int32)
        for t, x, y, w, h in recs:
            slot, objnum = slot_of(t), obj_of(t)
            ts = sets[slot] if slot < len(sets) else None
            if ts is None or objnum >= len(ts.objs) or ts.objs[objnum] is None:
                continue
            obj = ts.objs[objnum]
            holds = {c[1]: c[2] for row in obj[2] for c in row if len(c) == 3} if main and slot == 0 else {}
            try:
                grid = expand_slope(obj, w, h) if is_slope(obj) else expand(obj, w, h)
            except Exception:
                continue
            for gy, row in enumerate(grid):
                yy = y + gy
                if not 0 <= yy < H:
                    continue
                for gx, idx in enumerate(row):
                    xx = x + gx
                    if idx is not None and 0 <= xx < W:
                        s = idx >> 8
                        if s < len(sets) and sets[s] is not None:
                            cv[yy, xx] = idx
                            if main:
                                items[yy, xx] = holds.get(idx, 0)
        return cv

    cvs = {L: canvas(layers[L], L == 1) for L in (0, 1, 2)}

    # --- collision from the main layer (before the ? block remap)
    main = cvs[1]
    coll = np.zeros((H, W), np.uint16)
    heights = [bytes(TILE)]
    height_id = {}
    rail_kinds = {}
    for (ty, tx), idx in np.ndenumerate(main):
        if idx < 0:
            continue
        ts = sets[idx >> 8]
        e = ts.chk[(idx & 0xFF) * 8:(idx & 0xFF) * 8 + 8]
        typ = classify(e)
        hid = 0
        if typ == C_QBLOCK and e[2] & 0x20:
            hid = min(e[7] + 1, 15)       # one nobody sees until it is hit
        elif idx == 0x31 and items[ty, tx]:
            hid = 16 + int(items[ty, tx])
        elif idx == 0x30 and 0 < items[ty, tx] < 12:      # a brick with something in it
            typ, hid = C_QBLOCK, 32 + int(items[ty, tx])
        elif typ in (C_HARD, C_SPIKE, C_FENCE):
            hid = e[7]              # stone or wood; which way it points; which part of the net
        elif typ == C_EMPTY and e[7] and "rail" in names[idx >> 8]:
            typ, hid = C_RAIL, e[7]     # which line or arc
            rail_kinds[tx, ty] = e[7]
        if typ in (C_SLOPE, C_ONEWAY):
            if idx not in height_id:
                if len(heights) < 255:
                    height_id[idx] = len(heights)
                    heights.append(surface(e) if typ == C_SLOPE else bytes(TILE))
                else:
                    height_id[idx] = 0
            hid = height_id[idx]
        ground = e[5] & 15 if typ in (C_SOLID, C_SLOPE, C_ONEWAY) else 0     # ice, sand, belts...
        coll[ty, tx] = typ | (ground << 4) | (hid << 8)

    # dotted coin outlines (Pa0 0x3D) are not shown in a normal game
    for cv in cvs.values():
        cv[cv == 0x03D] = -1
    # ? blocks holding items show the plain animated ? block
    # A run of blocks an event puts there or takes away (sprite 191) is drawn with
    # one of these tiles, in the order of its settings
    o, s = blk[7]
    has_event = any(struct.unpack_from(">H", cdata, i)[0] == 191 for i in range(o, o + s - 15, 16))
    for cv in cvs.values():
        m = (cv >= 0x003) & (cv <= 0x00D)
        cv[m & (cv != 0x00B) & (cv != 0x00C)] = 0x031
        cv[(cv == 0x00B) | (cv == 0x00C)] = -1      # ledges nobody sees

    used = sorted(set(int(i) for cv in cvs.values() for i in np.unique(cv) if i >= 0))
    if not used:
        return None
    pa0 = sets[0] if sets else None
    # block sprites (? block, brick) are drawn with the Pa0 block tiles, and
    # a hit ? block turns into the used block: always pack these three
    if pa0 is not None and names[0].startswith("Pa0_jyotyu"):
        used = sorted(set(used) | {0x030, 0x031, 0x032, *CHUNKS} |
                      (set(t for t in EVENT_TILES if t) if has_event else set()))

    tiles = []
    for idx in used:
        t = sets[idx >> 8].tile(idx & 0xFF)
        if idx in BUSH_TILES and "".join(names[1:2]).startswith(("Pa1_nohara", "Pa1_daishizen")):
            key_bush(t)
        tiles.append(t)
    cell_of = {idx: i for i, idx in enumerate(used)}

    anims = []
    if pa0 is not None:
        for name, cell, fname, speed in ANIMS:
            if cell not in cell_of:
                continue
            fr = pa0.anim_frames(fname)
            if not fr:
                continue
            anims.append((cell_of[cell], len(tiles), len(fr), speed))
            tiles += fr

    # the rails: pictures of the tiles they cross, over what is there already
    rail_cells, seen = {}, {}
    if rail_kinds:
        theme = next(n for n in names if n and "rail" in n)
        for (tx, ty), img in sorted(rails.overlay(ROOT, rail_kinds, theme).items()):
            if not (0 <= tx < W and 0 <= ty < H):
                continue
            under = main[ty, tx]
            if int(under) in (c for _, c, _, _ in ANIMS):
                continue                # it has to go on turning or shining
            if under >= 0:
                img = rails.over(tiles[cell_of[int(under)]], img)
            key = img.tobytes()
            if key not in seen:
                seen[key] = len(tiles)
                tiles.append(img)
            rail_cells[ty, tx] = seen[key]

    n = len(tiles)
    cols = 1024 // TILE                    # 42 tiles per row at most
    cols = min(cols, max(1, math.ceil(math.sqrt(n))))
    rows = math.ceil(n / cols)
    sw, sh = pow2(cols * TILE), pow2(rows * TILE)
    if sw > 1024 or sh > 1024:
        print(f"  {course}-{area}: {n} tiles do not fit a 1024 sheet")
        return None
    sheet = np.zeros((sh, sw, 4), np.uint8)
    for i, t in enumerate(tiles):
        x, y = (i % cols) * TILE, (i // cols) * TILE
        sheet[y:y + TILE, x:x + TILE] = t

    def remap(cv):
        out = np.full((H, W), EMPTY, np.uint16)
        m = cv >= 0
        lut = np.full(max(used) + 1, EMPTY, np.uint32)
        for idx, c in cell_of.items():
            lut[idx] = c
        out[m] = lut[cv[m]]
        return out

    maps = {L: remap(cvs[L]) for L in (0, 1, 2)}
    for at, c in rail_cells.items():
        maps[1][at] = c

    # --- script blocks
    o, s = blk[1]
    time_limit = struct.unpack_from(">H", cdata, o + 10)[0] if s >= 12 else 300
    ents = []
    o, s = blk[6]
    for i in range(o, o + s - 19, 20):
        x, y = struct.unpack_from(">HH", cdata, i)
        eid, darea, dent, etype = cdata[i + 8:i + 12]
        zone = cdata[i + 13]
        flags = struct.unpack_from(">H", cdata, i + 16)[0]
        ents.append((eid, darea, dent, etype, x * 3 // 2, y * 3 // 2, flags, zone))
    sprites = []
    o, s = blk[7]
    for i in range(o, o + s - 15, 16):
        st, sx, sy = struct.unpack_from(">HHH", cdata, i)
        if st == 0xFFFF:
            break
        sprites.append((st, min(sx * 3 // 2, 65535), min(sy * 3 // 2, 65535),
                        cdata[i + 6:i + 12], cdata[i + 12]))

    def bg_id(b):
        o, s = blk[b]
        if s >= 16:
            for k in (10, 12, 14):
                v = struct.unpack_from(">H", cdata, o + k)[0]
                if v != 0x000A:
                    return v
        return 0xFFFF
    bga, bgb = bg_id(4), bg_id(5)

    zones = []
    o, s = blk[9]
    for i in range(o, o + s - 23, 24):
        zx, zy, zw, zh = struct.unpack_from(">HHHH", cdata, i)
        zid = cdata[i + 12]
        music = cdata[i + 22] if i + 22 < len(cdata) else 0
        zones.append((zx * 3 // 2, zy * 3 // 2, zw * 3 // 2, zh * 3 // 2, zid, music))

    bg = 0x101018FF if "chika" in "".join(names) else 0x5C94FCFF

    # --- write
    tag = f"{course}-{area}"
    from PIL import Image
    Image.fromarray(sheet).save(os.path.join(pngdir, tag + ".png"))
    hb = b"".join(heights)
    if len(hb) % 2:
        hb += b"\0"
    head = struct.pack(
        "<4sHHHHHHHHIh",
        MAGIC, W, H, sw, sh, cols, n, time_limit, len(heights),
        bg, cell_of.get(0x032, -1))
    an = list(anims) + [(0xFFFF, 0, 0, 0)] * (4 - len(anims))
    head += b"".join(struct.pack("<HHHH", *a) for a in an[:4])
    head += struct.pack("<HHH", len(sprites), len(ents), len(zones))
    body = bytearray()
    for L in (1, 0, 2):
        body += maps[L].astype("<u2").tobytes()
    body += coll.astype("<u2").tobytes()
    body += hb
    for st, sx, sy, raw, zone in sprites:
        body += struct.pack("<HHH6sBB", st, sx, sy, raw, zone, 0)
    for eid, darea, dent, etype, x, y, flags, zone in ents:
        body += struct.pack("<BBBBHHHBB", eid, darea, dent, etype, x, y, flags, zone, 0)
    for zx, zy, zw, zh, zid, music in zones:
        body += struct.pack("<HHHHBB", zx, zy, zw, zh, zid, music)
    body += struct.pack("<HHHH", bga, bgb, cell_of.get(0x031, 0xFFFF),
                        cell_of.get(0x030, 0xFFFF))
    # each zone's own backgrounds: three model ids, x and y scroll rate, x and y
    # offset in game units, the share of a zoom it follows (rates in 1/1000)
    zbgs = zone_backgrounds(cdata)
    # and the haze its theme lays over them
    global FOG
    if FOG is None:
        FOG = read_fog(os.path.join(os.path.dirname(STAGE_DIR), "Env", "Env_course.arc"))
    for pair, theme in zip(zbgs, zone_themes(cdata)):
        for layer, (models, rx, ry, ox, oy, zoom) in enumerate(pair):
            near, far, rgb = layer_fog(FOG, theme, layer)
            body += struct.pack("<HHHHHhhHhh4B", *models, round(rx * 1000), round(ry * 1000), ox, oy,
                                round(zoom * 1000), near, far, *rgb, theme if theme < 255 else 0)
    # the course's named areas (block 10): a liquid can be limited to one
    o, s = blk[10]
    locs = [(cdata[i + 8],) + tuple(v * 3 // 2 for v in struct.unpack_from(">HHHH", cdata, i))
            for i in range(o, o + s - 11, 12)]
    body += struct.pack("<H", len(locs))
    for loc in locs:
        body += struct.pack("<HHHHH", *loc)
    body += struct.pack("<H", HILL_THEMES.get("".join(names[1:2]), 0))
    # event tiles, then the course's paths (blocks 12 and 13): the camera and some
    # platforms follow them. Speeds stay in game units per frame, scaled like the rest.
    body += struct.pack("<H", len(EVENT_TILES + CHUNKS))
    for t in EVENT_TILES + CHUNKS:
        body += struct.pack("<H", cell_of.get(t, 0xFFFF) if t else 0xFFFF)
    o, s = blk[12]
    no = blk[13][0]
    body += struct.pack("<H", s // 8)
    for i in range(o, o + s - 7, 8):
        first, count, flags = struct.unpack_from(">HHH", cdata, i + 2)
        body += struct.pack("<HHH", cdata[i], count, flags)
        for k in range(first, first + count):
            x, y, sp, acc, wait = struct.unpack_from(">HHffh", cdata, no + 16 * k)
            body += struct.pack("<HHffHH", x * 3 // 2, y * 3 // 2, sp * 1.5, acc * 1.5, max(wait, 0), 0)
    o, s = blk[9]
    body += b"VIEW" + bytes(zone_view(cdata[i + 14], cdata[i + 15]) for i in range(o, o + s - 23, 24))
    with open(os.path.join(outdir, tag + ".lvl"), "wb") as f:
        f.write(head + body)
    for model in sorted({bga} | {shown_model(p[0][0]) for p in zbgs}):
        if model != 0xFFFF:
            render_bg_layer("bgA", model, pngdir)
    return (tag, W, H, n, len(sprites), len(ents), names)


# How many tiles high the Wii shows a zone to one player: the first height of each camera
# setting (by mode, then zoom; the others are for several players spread out).
_FOLLOW = (14, 14, 14, 20, 19, 17, 17, 17, 7, 17, 17)
_HEIGHTS = (_FOLLOW, _FOLLOW, (14, 14, 14, 19, 19, 19, 17, 17)) + ((14, 19, 24, 28, 17, 20, 16, 28, 7, 10.5),) * 3 + (_FOLLOW, _FOLLOW)


def zone_view(mode, zoom):
    """In half tiles, 0: not known."""
    row = _HEIGHTS[mode] if mode < len(_HEIGHTS) else ()
    return int(row[zoom] * 2) if zoom < len(row) else 0


def build_course(job):
    c, force, outdir, pngdir = job
    os.chdir(ROOT)
    src = os.path.join(STAGE_DIR, c + ".arc")
    arc, blob = read_archive(src)
    tags, lines = [], []
    for area in range(1, 5):
        if arc.get(f"course{area}.bin") is None:
            continue
        tag = f"{c}-{area}"
        lvl = os.path.join(outdir, tag + ".lvl")
        if (not force and os.path.exists(lvl)
                and os.path.getmtime(lvl) > os.path.getmtime(src)
                and os.path.getmtime(lvl) > os.path.getmtime(__file__)):
            tags.append(tag)
            continue
        try:
            r = build_area(arc, blob, c, area, outdir, pngdir)
        except Exception as e:
            lines.append(f"  {tag}: failed: {e}")
            r = None
        if r:
            tags.append(tag)
            lines.append(f"{tag}: {r[1]}x{r[2]} tiles, {r[3]} sheet tiles, "
                         f"{r[4]} sprites, {r[5]} entrances  {r[6]}")
    return tags, lines


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default=None, help="regex of courses to build")
    ap.add_argument("--outdir", default=None)
    ap.add_argument("--force", action="store_true")
    ap.add_argument("--pngdir", default=None)
    args = ap.parse_args()
    os.chdir(ROOT)
    outdir = args.outdir or os.path.join(ROOT, "build", "romfs", "lv")
    os.makedirs(outdir, exist_ok=True)
    pngdir = args.pngdir or outdir
    os.makedirs(pngdir, exist_ok=True)

    courses = sorted(f[:-4] for f in os.listdir(STAGE_DIR)
                     if re.match(r"^\d\d-\d\d\.arc$", f))
    if args.only:
        courses = [c for c in courses if re.search(args.only, c)]
    arealight.write(os.path.join(os.path.dirname(STAGE_DIR), "Env", "Env_course.arc"), os.path.join(outdir, "light.bin"))
    lightmaps.write(os.path.join(os.path.dirname(STAGE_DIR), "Env"), os.path.join(outdir, "lmap.bin"))
    render_hills(pngdir)
    render_goal(pngdir)
    index = []
    # a few courses at a time: each one is on its own
    with ProcessPoolExecutor(workers(250)) as pool:
        for tags, lines in pool.map(build_course, [(c, args.force, outdir, pngdir) for c in courses]):
            index += tags
            for line in lines:
                print(line)
    with open(os.path.join(outdir, "index.txt"), "w") as f:
        f.write("\n".join(index) + "\n")
    print(f"{len(index)} areas")
    return 0


if __name__ == "__main__":
    sys.exit(main())
