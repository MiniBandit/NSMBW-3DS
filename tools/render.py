"""render.py - small software rasteriser for posed BRRES models (offline).

Orthographic, z-buffered. Materials follow their GX alpha compare when it is
known (Model.mat_alpha): an "always" compare draws the texture opaque, other
compares cut out by the reference value, translucent (xlu) materials blend.
With smooth=True vertex normals are averaged so curved surfaces shade
smoothly (Gouraud) instead of showing flat facets."""

import math
import numpy as np
from brres import decode_tex0


class TexCache:
    def __init__(self, brs, lift_grey=False):
        self.brs = brs   # list of Brres to search
        self.cache = {}
        self.lift_grey = lift_grey

    def get(self, name):
        if name not in self.cache:
            for br in self.brs:
                g = br.groups.get("Textures(NW4R)", {})
                if name in g:
                    img = decode_tex0(br.d, g[name], br.groups.get("Palettes(NW4R)", {}).get(name))[2]
                    fmt = int.from_bytes(br.d[g[name] + 0x20:g[name] + 0x24], "big")
                    if fmt <= 3 and self.lift_grey:
                        # intensity textures (clouds, fog) are tinted by the
                        # game's shader; lifted towards white they read right
                        img = img.copy()
                        img[..., :3] = (140 + img[..., :3].astype(np.float32) * 0.45).astype(np.uint8)
                    self.cache[name] = img
                    break
            else:
                self.cache[name] = None
        return self.cache[name]


def rot_y(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s, 0], [0, 1, 0, 0], [-s, 0, c, 0], [0, 0, 0, 1]])


def _compare(c, a, ref):
    return [np.zeros_like(a, bool), a < ref, a == ref, a <= ref,
            a > ref, a != ref, a >= ref, np.ones_like(a, bool)][c]


def _alpha_pass(mode, a):
    c0, r0, c1, r1, op = mode
    p0, p1 = _compare(c0, a, r0), _compare(c1, a, r1)
    return [p0 & p1, p0 | p1, p0 ^ p1, ~(p0 ^ p1)][op]


def _wrap(i, n, mode):
    """GX texture wrap: 0 clamp, 1 repeat, 2 mirror."""
    if mode == 0:
        return np.clip(i, 0, n - 1)
    if mode == 2:
        m = i % (2 * n)
        return np.where(m < n, m, 2 * n - 1 - m)
    return i % n


LIGHT = np.array([-0.45, 0.55, 0.70])
LIGHT /= np.linalg.norm(LIGHT)


def render(parts, texcache, size, scale, center, view=np.eye(4), light=True,
           smooth=True, blend_all=False):
    """parts: list of (triangles, material->texture[, material->alpha mode]).
    x right, y up, camera looks down -z. Returns HxWx4 uint8 (straight alpha)."""
    W, H = size
    img = np.zeros((H, W, 4), np.float32)
    zbuf = np.full((H, W), -1e9)
    cx, cy = center

    # transform everything once; face normals in view space
    tris = []   # (screen pts, uv, tex, alpha mode, xlu, face normal, view pos)
    for part in parts:
        tri_iter, mat_tex = part[0], part[1]
        mat_alpha = part[2] if len(part) > 2 else None
        mat_wrap = part[3] if len(part) > 3 else {}
        for mname, tri, xlu in tri_iter:
            P = []
            for pos, uv in tri:
                p = view @ np.array([pos[0], pos[1], pos[2] if len(pos) > 2 else 0.0, 1.0])
                P.append(p[:3])
            n = np.cross(P[1] - P[0], P[2] - P[0])
            ln = np.linalg.norm(n)
            n = n / ln if ln > 0 else np.array([0.0, 0.0, 1.0])
            if n[2] < 0:
                n = -n
            mode = None
            if mat_alpha is not None:
                mode = mat_alpha.get(mname, (7, 0, 7, 0, 0))
            tris.append((P, [uv for _, uv in tri], texcache.get(mat_tex.get(mname, "")),
                         mode, xlu, n, mat_wrap.get(mname, (1, 1))))

    # smooth normals: average the faces meeting at each (rounded) position
    vnorm = {}
    if smooth:
        for P, _, _, _, _, n, _ in tris:
            for p in P:
                k = (round(p[0], 2), round(p[1], 2), round(p[2], 2))
                vnorm[k] = vnorm.get(k, 0) + n

    def shade_of(n):
        if not light:
            return 1.0
        ln = np.linalg.norm(n)
        if ln == 0:
            return 1.0
        n = n / ln
        return 0.62 + 0.48 * max(0.0, float(np.dot(n, LIGHT))) + 0.08 * (1 - abs(n[2]))

    # opaque first, translucent after
    order = tris if blend_all else [t for t in tris if not t[4]] + [t for t in tris if t[4]]
    for P, uvs, tex, mode, xlu, n, wrap in order:
        xlu = xlu or blend_all
        sx = [W / 2 + (p[0] - cx) * scale for p in P]
        sy = [H / 2 - (p[1] - cy) * scale for p in P]
        sz = [p[2] for p in P]
        x0, x1, x2 = sx
        y0, y1, y2 = sy
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-9:
            continue
        if smooth:
            vs = [shade_of(vnorm[(round(p[0], 2), round(p[1], 2), round(p[2], 2))]) for p in P]
        else:
            vs = [shade_of(n)] * 3
        minx, maxx = int(max(0, math.floor(min(sx)))), int(min(W - 1, math.ceil(max(sx))))
        miny, maxy = int(max(0, math.floor(min(sy)))), int(min(H - 1, math.ceil(max(sy))))
        if minx > maxx or miny > maxy:
            continue
        ys, xs = np.mgrid[miny:maxy + 1, minx:maxx + 1]
        px, py = xs + 0.5, ys + 0.5
        w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area
        w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area
        w2 = 1 - w0 - w1
        inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
        if not inside.any():
            continue
        z = w0 * sz[0] + w1 * sz[1] + w2 * sz[2]
        u = w0 * uvs[0][0] + w1 * uvs[1][0] + w2 * uvs[2][0]
        v = w0 * uvs[0][1] + w1 * uvs[1][1] + w2 * uvs[2][1]
        sh = w0 * vs[0] + w1 * vs[1] + w2 * vs[2]
        if tex is not None:
            th, tw = tex.shape[:2]
            tx = _wrap(np.floor(u * tw).astype(int), tw, wrap[0])
            ty = _wrap(np.floor(v * th).astype(int), th, wrap[1])
            col = tex[ty, tx].astype(np.float32)
        else:
            col = np.zeros(z.shape + (4,), np.float32) + np.array([200, 200, 200, 255])
        a = col[..., 3]
        if xlu:
            keep = a > 8
        elif mode is None:
            keep = a > 100                        # unknown: old cut-out rule
        else:
            keep = _alpha_pass(mode, a)
        zb = zbuf[miny:maxy + 1, minx:maxx + 1]
        ok = inside & (z > zb) & keep
        col[..., :3] *= sh[..., None]
        sub = img[miny:maxy + 1, minx:maxx + 1]
        if xlu:
            al = (a / 255.0)[..., None]
            blended = sub[..., :3] * (1 - al) + col[..., :3] * al
            sub[ok, :3] = blended[ok]
            sub[ok, 3] = np.maximum(sub[ok, 3], a[ok])
        else:
            sub[ok, :3] = col[ok, :3]
            sub[ok, 3] = 255
            zb[ok] = z[ok]
    return np.clip(img, 0, 255).astype(np.uint8)
