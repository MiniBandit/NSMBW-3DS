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
import os
import re
import struct
import sys

import numpy as np

from u8 import read_archive
from lz11 import decompress
from course import parse_bgdat, slot_of, obj_of
from render_bg import (tileset_names, load_objects, is_slope, expand,
                       expand_slope, STAGE_DIR, TEX_DIR, CELL, TILE, BORDER,
                       ATLAS_W, ATLAS_H)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EMPTY = 0xFFFF
MAGIC = b"NLV2"

# collision types (keep in sync with source/player.h)
C_EMPTY, C_SOLID, C_ONEWAY, C_SLOPE, C_COIN, C_QBLOCK, C_BRICK = range(7)
NO_SURFACE = 24

# Pa1_nohara bush/flower tiles sit on an opaque dark background in the atlas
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


def key_background(tile):
    """Flood-fill the most common edge colour from the edges to transparent."""
    from collections import Counter
    edge = np.concatenate([tile[0], tile[-1], tile[:, 0], tile[:, -1]])
    q = Counter(tuple(int(c) // 16 for c in px[:3]) for px in edge if px[3])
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


def surface(tile):
    """Per-column y of the first opaque pixel (24 = none)."""
    op = tile[..., 3] >= 128
    has = op.any(0)
    first = op.argmax(0)
    return bytes(np.where(has, first, NO_SURFACE).astype(np.uint8))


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
    if b3 & (0x01 | 0x40):
        return C_SOLID
    if b2 & 0x80:
        return C_ONEWAY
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
                os.replace(out, out + ".skipped")
            return
        Image.fromarray(img).save(out)
        print(f"  background {name}: {w}x{h}")
    except Exception as e:
        print(f"  background {name}: {e}")


HILLS = [("hill_S", "circle_ground", "circle_ground_S"),
         ("hill_M", "circle_ground", "circle_ground_M"),
         ("hill_L", "circle_ground", "circle_ground_L"),
         ("hill_D", "circle_ground_holeD", "circle_ground_holeD"),
         ("hill_D8", "circle_ground_holeD8", "circle_ground_holeD8")]
HILL_PX = 512           # rolling hill textures: model diameter -> this many px


def render_hills(pngdir):
    """Rolling hill models (sprites 212/355/360), drawn rotated in game."""
    from brres import Brres, Model
    from render import TexCache, render
    from PIL import Image
    for out, arcname, model in HILLS:
        path = os.path.join(pngdir, out + ".png")
        if os.path.exists(path) and os.path.getmtime(path) > os.path.getmtime(__file__):
            continue
        try:
            arc, blob = read_archive(os.path.join("extracted/files/Object", arcname + ".arc"))
            br = Brres(arc.get(arcname + ".brres").read(blob))
            m = Model(br, model)
            tris = list(m.triangles(m.world_mats()))
            P = np.array([v[0][:2] for _, vs, _ in tris for v in vs])
            r = float(np.abs(P).max())
            img = render([(tris, m.mat_tex, None, m.mat_wrap)], TexCache([br]), (HILL_PX, HILL_PX),
                         HILL_PX / (2 * r), (0.0, 0.0), light=False)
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


def build_area(arc, blob, course, area, outdir, pngdir):
    cdata = arc.get(f"course{area}.bin").read(blob)
    blk = blocks(cdata)
    names = tileset_names(cdata)
    sets = [get_tileset(n) for n in names]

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

    def canvas(recs):
        cv = np.full((H, W), -1, np.int32)
        for t, x, y, w, h in recs:
            slot, objnum = slot_of(t), obj_of(t)
            ts = sets[slot] if slot < len(sets) else None
            if ts is None or objnum >= len(ts.objs) or ts.objs[objnum] is None:
                continue
            obj = ts.objs[objnum]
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
        return cv

    cvs = {L: canvas(layers[L]) for L in (0, 1, 2)}

    # --- collision from the main layer (before the ? block remap)
    main = cvs[1]
    coll = np.zeros((H, W), np.uint16)
    heights = [bytes(TILE)]
    height_id = {}
    for (ty, tx), idx in np.ndenumerate(main):
        if idx < 0:
            continue
        ts = sets[idx >> 8]
        e = ts.chk[(idx & 0xFF) * 8:(idx & 0xFF) * 8 + 8]
        typ = classify(e)
        hid = 0
        if typ == C_QBLOCK and e[2] & 0x20:
            hid = min(e[7] + 1, 255)
        if typ in (C_SLOPE, C_ONEWAY):
            if idx not in height_id:
                if len(heights) < 255:
                    height_id[idx] = len(heights)
                    heights.append(surface(ts.tile(idx & 0xFF)))
                else:
                    height_id[idx] = 0
            hid = height_id[idx]
        coll[ty, tx] = typ | (hid << 8)

    # dotted coin outlines (Pa0 0x3D) are not shown in a normal game
    for cv in cvs.values():
        cv[cv == 0x03D] = -1
    # ? blocks holding items show the plain animated ? block
    for cv in cvs.values():
        m = (cv >= 0x003) & (cv <= 0x00D)
        cv[m] = 0x031

    used = sorted(set(int(i) for cv in cvs.values() for i in np.unique(cv) if i >= 0))
    if not used:
        return None
    pa0 = sets[0] if sets else None
    # block sprites (? block, brick) are drawn with the Pa0 block tiles, and
    # a hit ? block turns into the used block: always pack these three
    if pa0 is not None and names[0].startswith("Pa0_jyotyu"):
        used = sorted(set(used) | {0x030, 0x031, 0x032})

    tiles = []
    for idx in used:
        t = sets[idx >> 8].tile(idx & 0xFF)
        if idx in BUSH_TILES and names[1:2] == ["Pa1_nohara"]:
            key_background(t)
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
                        cdata[i + 6:i + 12]))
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
    for st, sx, sy, raw in sprites:
        body += struct.pack("<HHH6s", st, sx, sy, raw)
    for eid, darea, dent, etype, x, y, flags, zone in ents:
        body += struct.pack("<BBBBHHHBB", eid, darea, dent, etype, x, y, flags, zone, 0)
    for zx, zy, zw, zh, zid, music in zones:
        body += struct.pack("<HHHHBB", zx, zy, zw, zh, zid, music)
    body += struct.pack("<HHHH", bga, bgb, cell_of.get(0x031, 0xFFFF),
                        cell_of.get(0x030, 0xFFFF))
    with open(os.path.join(outdir, tag + ".lvl"), "wb") as f:
        f.write(head + body)
    if bga != 0xFFFF:
        render_bg_layer("bgA", bga, pngdir)
    return (tag, W, H, n, len(sprites), len(ents), names)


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
    render_hills(pngdir)
    render_goal(pngdir)
    index = []
    for c in courses:
        arc, blob = read_archive(os.path.join(STAGE_DIR, c + ".arc"))
        for area in range(1, 5):
            if arc.get(f"course{area}.bin") is None:
                continue
            tag = f"{c}-{area}"
            lvl = os.path.join(outdir, tag + ".lvl")
            src = os.path.join(STAGE_DIR, c + ".arc")
            if (not args.force and os.path.exists(lvl)
                    and os.path.getmtime(lvl) > os.path.getmtime(src)
                    and os.path.getmtime(lvl) > os.path.getmtime(__file__)):
                index.append(tag)
                continue
            try:
                r = build_area(arc, blob, c, area, outdir, pngdir)
            except Exception as e:
                print(f"  {tag}: failed: {e}")
                r = None
            if r:
                index.append(tag)
                print(f"{tag}: {r[1]}x{r[2]} tiles, {r[3]} sheet tiles, "
                      f"{r[4]} sprites, {r[5]} entrances  {r[6]}")
    with open(os.path.join(outdir, "index.txt"), "w") as f:
        f.write("\n".join(index) + "\n")
    print(f"{len(index)} areas")
    return 0


if __name__ == "__main__":
    sys.exit(main())
