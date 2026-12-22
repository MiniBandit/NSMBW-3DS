"""rails.py - the rails that lifts and Fuzzies travel on, drawn into the tiles.

The game keeps them as tiles without a picture (tile set Pa3_rail and its
relatives; byte 7 of the behaviour entry says which line or arc a tile is) and
draws a small tube model over each. They are seen straight on and never move,
so here the tubes are drawn once, into the pictures of the tiles they cross.
"""

import os
import numpy as np
from brres import Brres, Model, decode_tex0
from u8 import read_archive

TILE = 24
UNIT = 1.5                      # our pixels per unit of the game
SS = 4                          # samples per pixel, each way
STOP = 34

# tile kind -> (model, units its lower left corner is right of and above the tile's).
# Kinds not listed are other parts of the same model, or have nothing to draw.
PIECES = {
    1: ("rail_05", 0, 0), 2: ("rail_06", 0, 0), 4: ("rail_02", 0, 0),
    5: ("rail_01", 0, 0), 6: ("rail_00", 16, 0),
    9: ("rail_07", 0, 0), 11: ("rail_08", 0, 0),
    13: ("rail_03", 0, 0), 14: ("rail_04", 0, 0), 16: ("rail_09", 0, -1),
    17: ("rail_14", 0, 0), 18: ("rail_15", 0, 0), 19: ("rail_16", 0, 0), 20: ("rail_17", 0, 0),
    25: ("rail_12", 0, 0), 26: ("rail_13", -16, 0), 29: ("rail_11", 0, 0), 31: ("rail_10", 0, 0),
}

# the colours daUnitRail_c gives the material, by tile set: base, its strength,
# and the strength of the highlight
COLOURS = {"Pa3_rail": ((200, 150, 100), 150, 50), "Pa3_rail_white": ((160, 120, 120), 170, 55),
           "Pa3_MG_house_ami_rail": ((240, 170, 170), 255, 40)}

_brres = None
_drawn = {}


def _open(root):
    global _brres
    if _brres is None:
        arc, blob = read_archive(os.path.join(root, "extracted/files/Object/rail.arc"))
        _brres = Brres(arc.get("rail.brres").read(blob))
    return _brres


def _sphere_map(br, name):
    w, h, a = decode_tex0(br.d, br.groups["Textures(NW4R)"][name])
    return np.asarray(a, np.float32).reshape(h, w, 4)[..., :3] / 255


def _sample(img, nx, ny):
    h, w = img.shape[:2]
    x = np.clip(((nx * 0.5 + 0.5) * w).astype(int), 0, w - 1)
    y = np.clip(((0.5 - ny * 0.5) * h).astype(int), 0, h - 1)
    return img[y, x]


def draw(root, name, theme):
    """One model as (picture, pixels its left edge is left of the origin, pixels
    its top edge is above it); straight alpha."""
    key = (name, theme)
    if key in _drawn:
        return _drawn[key]
    br = _open(root)
    m = Model(br, name)
    tris = [t for _, t, _ in m.triangles(m.world_mats(), normals=True)]
    pts = np.array([[v[0][:3] for v in t] for t in tris], float)
    nrm = np.array([[v[2][:3] for v in t] for t in tris], float)
    left = int(np.ceil(-pts[..., 0].min() * UNIT)) + 1
    top = int(np.ceil(pts[..., 1].max() * UNIT)) + 1
    w = left + int(np.ceil(pts[..., 0].max() * UNIT)) + 1
    h = top + int(np.ceil(-pts[..., 1].min() * UNIT)) + 1
    W, H = w * SS, h * SS
    z = np.full((H, W), -1e9)
    N = np.zeros((H, W, 3))
    for P, n in zip(pts, nrm):
        x = (P[:, 0] * UNIT + left) * SS
        y = (top - P[:, 1] * UNIT) * SS
        x0, x1 = max(int(x.min()), 0), min(int(x.max()) + 2, W)
        y0, y1 = max(int(y.min()), 0), min(int(y.max()) + 2, H)
        den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(den) < 1e-9 or x0 >= x1 or y0 >= y1:
            continue
        gy, gx = np.mgrid[y0:y1, x0:x1] + 0.5
        a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
        b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
        c = 1 - a - b
        d = a * P[0, 2] + b * P[1, 2] + c * P[2, 2]
        inside = (a >= -1e-6) & (b >= -1e-6) & (c >= -1e-6) & (d > z[y0:y1, x0:x1])
        z[y0:y1, x0:x1][inside] = d[inside]
        nn = a[..., None] * n[0] + b[..., None] * n[1] + c[..., None] * n[2]
        N[y0:y1, x0:x1][inside] = nn[inside]
    hit = z > -1e8
    N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-6)
    base, amb, spec = COLOURS.get(theme, COLOURS["Pa3_rail"])
    # the material: one sphere map times the colour, two more added on top
    rgb = (_sample(_sphere_map(br, "lm_01mo"), N[..., 0], N[..., 1]) * (np.array(base) / 255) +
           _sample(_sphere_map(br, "lm_02mo"), N[..., 0], N[..., 1]) * (amb / 255) +
           _sample(_sphere_map(br, "test_env"), N[..., 0], N[..., 1]) * (spec / 255))
    rgb = np.clip(rgb, 0, 1) * hit[..., None]
    cover = hit.reshape(h, SS, w, SS).mean((1, 3))
    col = rgb.reshape(h, SS, w, SS, 3).mean((1, 3)) / np.maximum(cover, 1e-6)[..., None]
    img = np.concatenate([col, cover[..., None]], -1)
    _drawn[key] = (np.clip(img * 255 + 0.5, 0, 255).astype(np.uint8), left, top)
    return _drawn[key]


def over(dst, src):
    """src over dst, both straight alpha uint8."""
    a = src[..., 3:].astype(np.float32) / 255
    b = dst[..., 3:].astype(np.float32) / 255 * (1 - a)
    t = a + b
    rgb = (src[..., :3] * a + dst[..., :3] * b) / np.maximum(t, 1e-6)
    return np.concatenate([rgb, t * 255], -1).round().clip(0, 255).astype(np.uint8)


def _stops(kinds):
    """Where a rail runs into an end stop: a ball sits there. Pixels."""
    out = set()
    for (tx, ty), k in kinds.items():
        if k == 5:
            ends = [(tx, ty + 1, -1, 0), (tx + 1, ty + 1, 1, 0)]
        elif k == 6:
            ends = [(tx + 1, ty, 0, -1), (tx + 1, ty + 1, 0, 1)]
        elif k == 1:
            ends = [(tx, ty + 1, -1, 1), (tx + 1, ty, 1, -1)]
        elif k == 2:
            ends = [(tx, ty, -1, -1), (tx + 1, ty + 1, 1, 1)]
        else:
            continue
        for x, y, dx, dy in ends:
            if any(kinds.get((x + i, y + j)) == STOP and (x + i, y + j) != (tx, ty) for i in (-1, 0) for j in (-1, 0)
                   if (dx == 0 or (i == 0) == (dx > 0)) and (dy == 0 or (j == 0) == (dy > 0))):
                out.add((x * TILE + dx * 3, y * TILE + dy * 3))
    return out


def overlay(root, kinds, theme):
    """kinds: {(tx, ty): kind}. Returns {(tx, ty): 24x24 RGBA} to lay over the tiles."""
    out = {}

    def paste(name, x, y):              # x, y: the model's origin in pixels
        img, left, top = draw(root, name, theme)
        x0, y0 = x - left, y - top
        h, w = img.shape[:2]
        for ty in range(y0 // TILE, (y0 + h - 1) // TILE + 1):
            for tx in range(x0 // TILE, (x0 + w - 1) // TILE + 1):
                cell = np.zeros((TILE, TILE, 4), np.uint8)
                cx, cy = tx * TILE - x0, ty * TILE - y0
                sx, sy = max(cx, 0), max(cy, 0)
                part = img[sy:min(cy + TILE, h), sx:min(cx + TILE, w)]
                cell[sy - cy:sy - cy + part.shape[0], sx - cx:sx - cx + part.shape[1]] = part
                if cell[..., 3].any():
                    out[tx, ty] = over(out[tx, ty], cell) if (tx, ty) in out else cell

    for (tx, ty), k in sorted(kinds.items()):
        if k in PIECES:
            name, dx, dy = PIECES[k]
            # the tubes lie a unit above the line things travel on
            paste(name, int(round(tx * TILE + dx * UNIT)), int(round((ty + 1) * TILE - (dy + 1) * UNIT)))
    for x, y in sorted(_stops(kinds)):
        paste("tama_00", x, y - 1)
    return out
