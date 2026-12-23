#!/usr/bin/env python3
"""
brres.py - minimal NW4R BRRES reader for NSMBW: MDL0 (v11) models, TEX0
textures, CHR0 skeletal animations. Enough to pose a model and render it.

Only what the NSMBW player/enemy models use is supported.
"""

import math
import struct

import numpy as np


def u8(d, o): return d[o]
def u16(d, o): return struct.unpack_from(">H", d, o)[0]
def s16(d, o): return struct.unpack_from(">h", d, o)[0]
def u32(d, o): return struct.unpack_from(">I", d, o)[0]
def s32(d, o): return struct.unpack_from(">i", d, o)[0]
def f32(d, o): return struct.unpack_from(">f", d, o)[0]


def name_at(d, o):
    return d[o:o + 128].split(b"\0")[0].decode("ascii", "replace")


def group(d, off):
    """Resource index group -> list of (name, absolute data offset)."""
    n = u32(d, off + 4)
    out = []
    for i in range(1, n + 1):
        e = off + 8 + 16 * i
        no, do = u32(d, e + 8), u32(d, e + 12)
        out.append((name_at(d, off + no), off + do))
    return out


class Brres:
    def __init__(self, data):
        self.d = data
        assert data[:4] == b"bres"
        root = u16(data, 0x0C)
        self.groups = {}
        for gname, goff in group(data, root + 8):
            self.groups[gname] = dict(group(data, goff))

    def get(self, kind, name):
        return self.groups[kind][name]


# ------------------------------------------------------------------ TEX0

def _rgb565(v):
    return ((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31


def decode_tex0(d, off, pal=None):
    """Return (w, h, RGBA uint8 array HxWx4) for a TEX0 at off. pal: offset of
    the PLT0 for the palette formats (8 C4, 9 C8)."""
    data_off = s32(d, off + 0x10)
    w, h = u16(d, off + 0x1C), u16(d, off + 0x1E)
    fmt = u32(d, off + 0x20)
    src = off + data_off
    out = np.zeros((h, w, 4), np.uint8)
    if fmt in (8, 9):
        if pal is None:
            return w, h, np.full((h, w, 4), 255, np.uint8)
        n, pf, po = u16(d, pal + 0x1C), u32(d, pal + 0x18), pal + u32(d, pal + 0x10)
        cols = []
        for i in range(n):
            v = u16(d, po + 2 * i)
            if pf == 0:
                cols.append((v & 255,) * 3 + (v >> 8,))
            elif pf == 1:
                cols.append(_rgb565(v) + (255,))
            elif v & 0x8000:
                cols.append(tuple(((v >> s) & 31) * 255 // 31 for s in (10, 5, 0)) + (255,))
            else:
                cols.append(tuple(((v >> s) & 15) * 17 for s in (8, 4, 0)) + ((v >> 12) * 255 // 7,))
        cols += [(0, 0, 0, 0)] * (256 - len(cols))
        bh, pos = (8 if fmt == 8 else 4), src
        for by in range(0, h, bh):
            for bx in range(0, w, 8):
                for i in range(8 * bh):
                    k = d[pos + i] if fmt == 9 else (d[pos + i // 2] >> (0 if i & 1 else 4)) & 15
                    if by + i // 8 < h and bx + i % 8 < w:
                        out[by + i // 8, bx + i % 8] = cols[k]
                pos += 32
        return w, h, out
    # block sizes per format
    bw, bh = {0: (8, 8), 1: (8, 4), 2: (8, 4), 3: (4, 4), 4: (4, 4), 5: (4, 4),
              6: (4, 4), 14: (8, 8)}[fmt]
    pos = src
    for by in range(0, h, bh):
        for bx in range(0, w, bw):
            if fmt == 14:   # CMPR: 2x2 sub-blocks of DXT1
                for sy in range(2):
                    for sx in range(2):
                        c0, c1 = u16(d, pos), u16(d, pos + 2)
                        bits = u32(d, pos + 4)
                        pos += 8
                        p0, p1 = _rgb565(c0), _rgb565(c1)
                        if c0 > c1:
                            pal = [p0 + (255,), p1 + (255,),
                                   tuple((2 * a + b) // 3 for a, b in zip(p0, p1)) + (255,),
                                   tuple((a + 2 * b) // 3 for a, b in zip(p0, p1)) + (255,)]
                        else:
                            pal = [p0 + (255,), p1 + (255,),
                                   tuple((a + b) // 2 for a, b in zip(p0, p1)) + (255,),
                                   (0, 0, 0, 0)]
                        for py in range(4):
                            for px in range(4):
                                idx = (bits >> (30 - 2 * (py * 4 + px))) & 3
                                y, x = by + sy * 4 + py, bx + sx * 4 + px
                                if y < h and x < w:
                                    out[y, x] = pal[idx]
                continue
            if fmt == 6:    # RGBA8: AR block then GB block
                for py in range(4):
                    for px in range(4):
                        i = py * 4 + px
                        a, r = d[pos + i * 2], d[pos + i * 2 + 1]
                        g, b = d[pos + 32 + i * 2], d[pos + 32 + i * 2 + 1]
                        y, x = by + py, bx + px
                        if y < h and x < w:
                            out[y, x] = (r, g, b, a)
                pos += 64
                continue
            for py in range(bh):
                for px in range(bw):
                    y, x = by + py, bx + px
                    if fmt == 0:    # I4
                        byte = d[pos + (py * bw + px) // 2]
                        v = (byte >> 4) if px % 2 == 0 else (byte & 15)
                        v *= 17
                        c = (v, v, v, v)
                    elif fmt == 1:  # I8
                        v = d[pos + py * bw + px]
                        c = (v, v, v, v)
                    elif fmt == 2:  # IA4
                        byte = d[pos + py * bw + px]
                        c = ((byte & 15) * 17,) * 3 + ((byte >> 4) * 17,)
                    elif fmt == 3:  # IA8
                        a, i = d[pos + (py * bw + px) * 2], d[pos + (py * bw + px) * 2 + 1]
                        c = (i, i, i, a)
                    elif fmt == 4:  # RGB565
                        c = _rgb565(u16(d, pos + (py * bw + px) * 2)) + (255,)
                    elif fmt == 5:  # RGB5A3
                        v = u16(d, pos + (py * bw + px) * 2)
                        if v & 0x8000:
                            c = (((v >> 10) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31,
                                 (v & 31) * 255 // 31, 255)
                        else:
                            c = (((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17,
                                 (v & 15) * 17, ((v >> 12) & 7) * 255 // 7)
                    if y < h and x < w:
                        out[y, x] = c
            pos += {0: 32, 1: 32, 2: 32, 3: 32, 4: 32, 5: 32}[fmt]
    return w, h, out


# ------------------------------------------------------------------ MDL0

def mtx34(d, o):
    m = np.array(struct.unpack_from(">12f", d, o), np.float64).reshape(3, 4)
    r = np.eye(4)
    r[:3, :] = m
    return r


class Bone:
    pass


class Model:
    def __init__(self, br, name):
        d = self.d = br.d
        off = self.off = br.get("3DModels(NW4R)", name)
        ver = u32(d, off + 8)
        nsec = {9: 11, 10: 11, 11: 14}[ver]
        secs = [s32(d, off + 0x10 + 4 * i) for i in range(nsec)]
        self.secs = secs

        def sec(i):
            return group(d, off + secs[i]) if secs[i] else []

        hdr = off + 0x10 + 4 * nsec + 4
        mtx_tab = hdr + u32(d, hdr + 0x24)
        n = u32(d, mtx_tab)
        self.mtx_to_node = [s32(d, mtx_tab + 4 + 4 * i) for i in range(n)]

        # bones
        self.bones = []
        self.bone_by_off = {}
        for bname, bo in sec(1):
            b = Bone()
            b.name = bname
            b.off = bo
            b.index = u32(d, bo + 0x0C)
            b.mtx_id = u32(d, bo + 0x10)
            b.flags = u32(d, bo + 0x14)
            b.scale = np.array(struct.unpack_from(">3f", d, bo + 0x20))
            b.rot = np.array(struct.unpack_from(">3f", d, bo + 0x2C))
            b.trans = np.array(struct.unpack_from(">3f", d, bo + 0x38))
            p = s32(d, bo + 0x5C)
            b.parent_off = bo + p if p else None
            b.bind = mtx34(d, bo + 0x70)
            b.inv_bind = mtx34(d, bo + 0xA0)
            self.bones.append(b)
            self.bone_by_off[bo] = b
        self.bones.sort(key=lambda b: b.index)
        for b in self.bones:
            b.parent = self.bone_by_off.get(b.parent_off)
        self.bone_by_name = {b.name: b for b in self.bones}

        # envelopes from NodeMix bytecode: matrix id -> [(node matrix id, weight)]
        self.envelopes = {}
        defs = dict(sec(0))
        if "NodeMix" in defs:
            p = defs["NodeMix"]
            while True:
                op = d[p]
                if op == 0x01:
                    break
                if op == 0x03:
                    mid = u16(d, p + 1)
                    cnt = d[p + 3]
                    lst = []
                    q = p + 4
                    for _ in range(cnt):
                        lst.append((u16(d, q), f32(d, q + 2)))
                        q += 6
                    self.envelopes[mid] = lst
                    p = q
                elif op == 0x05:
                    p += 5
                else:
                    raise ValueError(f"NodeMix op {op:#x}")
        self.draw = []
        for key in ("DrawOpa", "DrawXlu"):
            if key in defs:
                p = defs[key]
                while d[p] == 0x04:
                    self.draw.append((u16(d, p + 1), u16(d, p + 3), u16(d, p + 5),
                                      key == "DrawXlu"))
                    p += 8

        self.vtx = [self._array(o, "pos") for _, o in sec(2)]
        self.nrm = [self._array(o, "nrm") for _, o in sec(3)] if secs[3] else []
        self.clr = [o for _, o in sec(4)] if secs[4] else []
        self.uv = [self._array(o, "uv") for _, o in sec(5)] if secs[5] else []
        self.materials = [(n, o) for n, o in sec(8)]
        self.objects = [(n, o) for n, o in sec(10)]
        # material -> first texture name
        self.mat_tex = {}
        self.mat_wrap = {}
        for mname, mo in self.materials:
            ntex = u32(d, mo + 0x2C)
            lo = s32(d, mo + 0x30)
            if ntex and lo:
                t = mo + lo
                tn = name_at(d, t + s32(d, t))
                if tn.startswith("texMask") and ntex > 1:   # roads: the picture is layer 1
                    t += 0x34
                    tn = name_at(d, t + s32(d, t))
                self.mat_tex[mname] = tn
                # GX wrap modes of the first texture layer: 0 clamp, 1 repeat, 2 mirror
                self.mat_wrap[mname] = (u32(d, t + 0x18), u32(d, t + 0x1C))
        # material -> GX alpha compare (comp0, ref0, comp1, ref1, op), found as
        # the BP register 0xF3 write in the material's display list
        self.mat_alpha = {}
        for mname, mo in self.materials:
            seg = d[mo:mo + min(u32(d, mo), 0x2000)]
            i = seg.find(b"\x61\xf3")
            if i >= 0:
                v = int.from_bytes(seg[i + 2:i + 5], "big")
                self.mat_alpha[mname] = ((v >> 16) & 7, v & 255, (v >> 19) & 7, (v >> 8) & 255, (v >> 22) & 3)

    def _array(self, o, kind):
        d = self.d
        doff = u32(d, o + 8)
        comp = u32(d, o + 0x14)
        fmt = u32(d, o + 0x18)
        div = d[o + 0x1C]
        stride = d[o + 0x1D]
        count = u16(d, o + 0x1E)
        if kind == "pos":
            ncomp = 3 if comp == 1 else 2
        elif kind == "nrm":
            ncomp = 3
        else:
            ncomp = 2 if comp == 1 else 1
        f = {0: "B", 1: "b", 2: "H", 3: "h", 4: "f"}[fmt]
        size = struct.calcsize(f)
        arr = np.zeros((count, ncomp))
        for i in range(count):
            for c in range(ncomp):
                v = struct.unpack_from(">" + f, d, o + doff + i * stride + c * size)[0]
                arr[i, c] = v if fmt == 4 else v / (1 << div)
        return arr

    # -------------------------------------------------- posing

    def world_mats(self, local=None):
        """World matrix per bone. local: what Chr0.local returns (defaults to
        the bind pose)."""
        W = {}
        size = {}        # each bone's own stretch
        for b in self.bones:
            L = local.get(b.name) if local else None
            if L is None:
                L, size[b.index], own = srt_matrix(b.scale, b.rot, b.trans), b.scale, b.flags & 0x20
            else:
                L, size[b.index], own = L
            if own and b.parent:             # it doesn't take on the stretch of the bone above
                up = np.asarray(size[b.parent.index], float)
                L = L.copy()
                L[:3, :3] /= np.where(np.abs(up) > 1e-6, up, 1.0)[:, None]
            W[b.index] = (W[b.parent.index] @ L) if b.parent else L
        return W

    def matrix_for_id(self, mid, W):
        """Skinning matrix for a matrix id (model-space vertex -> posed)."""
        if mid in self.envelopes:
            m = np.zeros((4, 4))
            for nid, w in self.envelopes[mid]:
                bone = self.bones[self.mtx_to_node[nid]]
                m += w * (W[bone.index] @ bone.inv_bind)
            return m
        bone = self.bones[self.mtx_to_node[mid]]
        return W[bone.index]

    # -------------------------------------------------- geometry

    def triangles(self, W, normals=False):
        """Yield (material name, [(pos3, uv2)]*3) for every triangle; with
        normals=True each vertex is (pos3, uv2, unit normal)."""
        d = self.d
        for mat_i, obj_i, bone_i, xlu in self.draw:
            oname, o = self.objects[obj_i]
            mname = self.materials[mat_i][0]
            single = s32(d, o + 8)
            vcd_lo, vcd_hi = u32(d, o + 0x0C), u32(d, o + 0x10)
            prim_size = u32(d, o + 0x24)
            prim_off = o + 0x24 + s32(d, o + 0x2C)
            pos_i = s16(d, o + 0x48)
            uv_i = s16(d, o + 0x50)
            nrm_i = s16(d, o + 0x4A)
            # attribute layout from the VCD
            attrs = []
            if vcd_lo & 1:
                attrs.append(("pnmtx", 1))
            for t in range(8):
                if vcd_lo & (1 << (t + 1)):
                    attrs.append(("texmtx", 1))
            for name, shift in (("pos", 9), ("nrm", 11), ("clr0", 13), ("clr1", 15)):
                k = (vcd_lo >> shift) & 3
                if k:
                    attrs.append((name, k))
            for t in range(8):
                k = (vcd_hi >> (2 * t)) & 3
                if k:
                    attrs.append((f"uv{t}", k))

            slot_mtx = {}
            if single >= 0:
                fixed = self.matrix_for_id(single, W)
            else:
                fixed = None
            p = prim_off
            end = prim_off + prim_size
            while p < end:
                op = d[p]
                if op == 0x00:
                    p += 1
                    continue
                if op in (0x20, 0x28, 0x30, 0x38):
                    idx, addr = u16(d, p + 1), u16(d, p + 3)
                    if op == 0x20:
                        slot_mtx[(addr & 0xFFF) // 12] = idx
                    p += 5
                    continue
                if op & 0xF8 in (0x80, 0x90, 0x98, 0xA0):
                    prim = op & 0xF8
                    cnt = u16(d, p + 1)
                    p += 3
                    verts = []
                    for _ in range(cnt):
                        v = {}
                        for name, k in attrs:
                            if k == 1:
                                val = d[p]
                                p += 1
                            elif k == 2:
                                val = d[p]
                                p += 1
                            else:
                                val = u16(d, p)
                                p += 2
                            v[name] = val
                        verts.append(v)
                    tris = []
                    if prim == 0x90:
                        tris = [verts[i:i + 3] for i in range(0, cnt - 2, 3)]
                    elif prim == 0x98:
                        for i in range(cnt - 2):
                            tri = verts[i:i + 3]
                            if i % 2:
                                tri = [tri[1], tri[0], tri[2]]
                            tris.append(tri)
                    elif prim == 0xA0:
                        tris = [[verts[0], verts[i], verts[i + 1]] for i in range(1, cnt - 1)]
                    elif prim == 0x80:
                        for i in range(0, cnt, 4):
                            q = verts[i:i + 4]
                            tris += [[q[0], q[1], q[2]], [q[0], q[2], q[3]]]
                    for tri in tris:
                        out = []
                        for v in tri:
                            pos = self.vtx[pos_i][v["pos"]]
                            if fixed is not None:
                                M = fixed
                            else:
                                M = self.matrix_for_id(slot_mtx[v["pnmtx"] // 3], W)
                            pp = M @ np.array([pos[0], pos[1], pos[2] if len(pos) > 2 else 0.0, 1.0])
                            uv = self.uv[uv_i][v["uv0"]] if ("uv0" in v and uv_i >= 0) else (0, 0)
                            if normals:
                                n = np.array([0.0, 0.0, 1.0])
                                if "nrm" in v and 0 <= nrm_i < len(self.nrm):
                                    n = self.nrm[nrm_i][v["nrm"]]
                                n = np.asarray(M)[:3, :3] @ n
                                out.append((pp[:3], uv, n / max(np.linalg.norm(n), 1e-9)))
                            else:
                                out.append((pp[:3], uv))
                        yield mname, out, xlu
                    continue
                raise ValueError(f"display list op {op:#x} in {oname}")


def srt_matrix(s, r_deg, t):
    rx, ry, rz = [math.radians(a) for a in r_deg]
    cx, sx_ = math.cos(rx), math.sin(rx)
    cy, sy_ = math.cos(ry), math.sin(ry)
    cz, sz_ = math.cos(rz), math.sin(rz)
    Rx = np.array([[1, 0, 0], [0, cx, -sx_], [0, sx_, cx]])
    Ry = np.array([[cy, 0, sy_], [0, 1, 0], [-sy_, 0, cy]])
    Rz = np.array([[cz, -sz_, 0], [sz_, cz, 0], [0, 0, 1]])
    R = Rz @ Ry @ Rx
    m = np.eye(4)
    m[:3, :3] = R * np.array(s)[None, :]
    m[:3, 3] = t
    return m


# ------------------------------------------------------------------ CHR0

def _hermite(f0, v0, t0, f1, v1, t1, f):
    span = f1 - f0
    if span <= 0:
        return v0
    t = (f - f0) / span
    t2, t3 = t * t, t * t * t
    return (v0 * (2 * t3 - 3 * t2 + 1) + v1 * (-2 * t3 + 3 * t2)
            + t0 * span * (t3 - 2 * t2 + t) + t1 * span * (t3 - t2))


class Track:
    """One animated scalar: keyframes (hermite) or a per-frame table."""

    def __init__(self, keys=None, table=None):
        self.keys = keys
        self.table = table

    def at(self, f):
        if self.table is not None:
            i = int(f)
            if i >= len(self.table) - 1:
                return self.table[-1]
            a = f - i
            return self.table[i] * (1 - a) + self.table[i + 1] * a
        k = self.keys
        if f <= k[0][0]:
            return k[0][1]
        if f >= k[-1][0]:
            return k[-1][1]
        for i in range(len(k) - 1):
            if k[i][0] <= f <= k[i + 1][0]:
                return _hermite(k[i][0], k[i][1], k[i][2],
                                k[i + 1][0], k[i + 1][1], k[i + 1][2], f)
        return k[-1][1]


def _read_track(d, p, fmt, frames, is_rot):
    if is_rot and fmt in (4, 5, 6):        # linear tables
        if fmt == 6:
            return Track(table=[f32(d, p + 4 * i) for i in range(frames + 1)])
        step, base = f32(d, p), f32(d, p + 4)
        q = p + 8
        if fmt == 4:
            return Track(table=[base + step * d[q + i] for i in range(frames + 1)])
        return Track(table=[base + step * u16(d, q + 2 * i) for i in range(frames + 1)])
    if not is_rot and fmt == 4:            # linear f32 table (trans/scale)
        return Track(table=[f32(d, p + 4 * i) for i in range(frames + 1)])
    cnt = u16(d, p)
    keys = []
    if fmt == 3:                           # I12
        q = p + 8
        for i in range(cnt):
            keys.append((f32(d, q), f32(d, q + 4), f32(d, q + 8)))
            q += 12
    elif fmt == 1:                         # I4
        step, base = f32(d, p + 8), f32(d, p + 12)
        q = p + 16
        for i in range(cnt):
            v = u32(d, q)
            fr = v >> 24
            val = (v >> 12) & 0xFFF
            tan = v & 0xFFF
            if tan & 0x800:
                tan -= 0x1000
            keys.append((float(fr), base + step * val, tan / 32.0))
            q += 4
    elif fmt == 2:                         # I6
        step, base = f32(d, p + 8), f32(d, p + 12)
        q = p + 16
        for i in range(cnt):
            fr = u16(d, q) / 32.0
            val = u16(d, q + 2)
            tan = s16(d, q + 4) / 256.0
            keys.append((fr, base + step * val, tan))
            q += 6
    else:
        raise ValueError(f"track format {fmt}")
    return Track(keys=keys)


class Chr0:
    def __init__(self, br, name):
        d = br.d
        o = br.get("AnmChr(NW4R)", name)
        self.frames = u16(d, o + 0x20)
        self.loop = bool(u32(d, o + 0x24))
        self.bones = {}
        for bname, e in group(d, o + u32(d, o + 0x10)):
            code = u32(d, e + 4)
            p = e + 8
            sfmt = (code >> 25) & 3
            rfmt = (code >> 27) & 7
            tfmt = (code >> 30) & 3
            tracks = {}
            iso = bool(code & (1 << 4))

            def comp(kind, axes, exists_bit, fixed_bit0, fmt, is_rot):
                nonlocal p
                if not (code & (1 << exists_bit)):
                    return
                for ai, ax in enumerate(axes):
                    fixed = code & (1 << (fixed_bit0 + ai))
                    if fixed:
                        tracks[kind + ax] = Track(table=[f32(d, p)])
                    else:
                        tracks[kind + ax] = _read_track(d, e + s32(d, p), fmt,
                                                        self.frames, is_rot)
                    p += 4

            comp("s", "x" if iso else "xyz", 22, 13, sfmt, False)
            if iso and "sx" in tracks:
                tracks["sy"] = tracks["sz"] = tracks["sx"]
            comp("r", "xyz", 23, 16, rfmt, True)
            comp("t", "xyz", 24, 19, tfmt, False)
            self.bones[bname] = (code, tracks)

    def local(self, model, f):
        """{bone name: (4x4 local transform, scale, keeps its own size)} at frame f."""
        out = {}
        for b in model.bones:
            if b.name not in self.bones:
                continue
            code, tr = self.bones[b.name]
            s = [tr["s" + a].at(f) if ("s" + a) in tr else (b.scale[i] if code & (1 << 7) else 1.0)
                 for i, a in enumerate("xyz")]
            r = [tr["r" + a].at(f) if ("r" + a) in tr else (b.rot[i] if code & (1 << 8) else 0.0)
                 for i, a in enumerate("xyz")]
            t = [tr["t" + a].at(f) if ("t" + a) in tr else (b.trans[i] if code & (1 << 9) else 0.0)
                 for i, a in enumerate("xyz")]
            if code & (1 << 3):
                s = [1.0, 1.0, 1.0]
            if code & (1 << 5):
                r = [0.0, 0.0, 0.0]
            if code & (1 << 6):
                t = [0.0, 0.0, 0.0]
            out[b.name] = srt_matrix(s, r, t), s, code & (1 << 10)
        return out
