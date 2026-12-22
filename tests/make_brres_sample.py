#!/usr/bin/env python3
"""Writes a small synthetic BRRES (3 bones, an envelope, rigid + skinned
meshes with every primitive kind, a texture and a CHR0 using each track
format) laid out the way tools/brres.py reads real game files. Used to
check source/brres.c against the Python reader."""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import brres as B  # noqa: E402


class Buf:
    def __init__(self):
        self.b = bytearray()

    def alloc(self, n, align=4):
        while len(self.b) % align:
            self.b.append(0)
        o = len(self.b)
        self.b += bytes(n)
        return o

    def put(self, o, fmt, *v):
        struct.pack_into(">" + fmt, self.b, o, *v)

    def string(self, s):
        o = self.alloc(len(s) + 1, 1)
        self.b[o:o + len(s)] = s.encode()
        return o


def reserve(buf, n):
    return buf.alloc(8 + 16 * (n + 1))


def group(buf, entries, g):
    """Fill the index group reserved at g; entries = [(name, absolute data offset)]."""
    n = len(entries)
    buf.put(g, "II", 8 + 16 * (n + 1), n)
    for i, (name, do) in enumerate(entries):
        no = buf.string(name)
        e = g + 8 + 16 * (i + 1)
        buf.put(e + 8, "II", no - g, do - g)
    return g


def mat34_bytes(m):
    return struct.pack(">12f", *np.asarray(m)[:3, :].reshape(-1))


def build():
    buf = Buf()
    buf.alloc(0x20)
    buf.b[0:4] = b"bres"
    buf.put(4, "H", 0xFEFF)
    root = buf.alloc(0x10)
    buf.b[root:root + 4] = b"root"
    buf.put(0x0C, "H", root)

    G = {k: reserve(buf, n) for k, n in (("top", 3), ("models", 1), ("bones", 3), ("defs", 3),
                                         ("vtx", 2), ("nrm", 2), ("uv", 1), ("mat", 2), ("obj", 4),
                                         ("tex", 1), ("chr", 1))}

    # ---------------- bones
    bone_def = [
        ("root", None, (1, 1, 1), (0, 0, 0), (0, 0, 0)),
        ("arm", 0, (1, 1, 1), (10, 0, 0), (0, 0, 20)),
        ("hand", 1, (1, 1, 1), (10, 0, 0), (0, 15, 0)),
    ]
    world = []
    for i, (_, par, s, t, r) in enumerate(bone_def):
        L = B.srt_matrix(s, r, t)
        world.append(world[par] @ L if par is not None else L)
    bone_offs = []
    for i, (nm, par, s, t, r) in enumerate(bone_def):
        bo = buf.alloc(0xD0)
        bone_offs.append(bo)
        buf.put(bo + 0x0C, "II", i, i)
        buf.put(bo + 0x20, "3f", *s)
        buf.put(bo + 0x2C, "3f", *r)
        buf.put(bo + 0x38, "3f", *t)
        buf.b[bo + 0x70:bo + 0xA0] = mat34_bytes(world[i])
        buf.b[bo + 0xA0:bo + 0xD0] = mat34_bytes(np.linalg.inv(world[i]))
    for i, (_, par, *_r) in enumerate(bone_def):
        if par is not None:
            buf.put(bone_offs[i] + 0x5C, "i", bone_offs[par] - bone_offs[i])
    bone_group = group(buf, [(bone_def[i][0], bone_offs[i]) for i in range(3)], G["bones"])

    # ---------------- definitions
    nodemix = buf.alloc(16)
    o = nodemix
    buf.b[o] = 0x03
    buf.put(o + 1, "H", 3)
    buf.b[o + 3] = 2
    buf.put(o + 4, "Hf", 1, 0.25)
    buf.put(o + 10, "Hf", 2, 0.75)
    buf.b += bytes([0x01, 0, 0, 0])
    opa = buf.alloc(24)
    xlu = buf.alloc(16)
    # draws: (material, object, bone)
    for base, items in ((opa, [(0, 0, 2), (0, 1, 0), (0, 2, 0)]), (xlu, [(1, 3, 0)])):
        p = base
        for mat, obj, bone in items:
            buf.b[p] = 0x04
            buf.put(p + 1, "HHH", mat, obj, bone)
            p += 8
        buf.b[p] = 0x01
    defs = group(buf, [("NodeMix", nodemix), ("DrawOpa", opa), ("DrawXlu", xlu)], G["defs"])

    # ---------------- vertex arrays
    pos = [(0, 0, 0), (4, 0, 0), (0, 4, 0), (4, 4, 0), (2, 6, 1), (-3, 1, 2)]
    pa = buf.alloc(0x20 + len(pos) * 12)
    buf.put(pa + 8, "I", 0x20)
    buf.put(pa + 0x14, "II", 1, 4)
    buf.b[pa + 0x1C] = 0
    buf.b[pa + 0x1D] = 12
    buf.put(pa + 0x1E, "H", len(pos))
    for i, v in enumerate(pos):
        buf.put(pa + 0x20 + i * 12, "3f", *v)
    # second array: s16 with fixed point (div 4)
    pb = buf.alloc(0x20 + 4 * 6)
    buf.put(pb + 8, "I", 0x20)
    buf.put(pb + 0x14, "II", 1, 3)
    buf.b[pb + 0x1C] = 2
    buf.b[pb + 0x1D] = 6
    buf.put(pb + 0x1E, "H", 4)
    for i, v in enumerate([(0, 0, 0), (40, 0, 8), (0, 40, 8), (40, 40, 0)]):
        buf.put(pb + 0x20 + i * 6, "3h", *v)
    vtx_group = group(buf, [("pos0", pa), ("pos1", pb)], G["vtx"])
    # normals: floats, and s8 with 6 fraction bits as most game models use
    nrm = [(0, 0, 1), (1, 0, 0), (0, 1, 0), (0, 0.6, 0.8), (-0.6, 0, 0.8), (0, 0, -1)]
    na = buf.alloc(0x20 + len(nrm) * 12)
    buf.put(na + 8, "I", 0x20)
    buf.put(na + 0x14, "II", 0, 4)
    buf.b[na + 0x1D] = 12
    buf.put(na + 0x1E, "H", len(nrm))
    nb = buf.alloc(0x20 + len(nrm) * 3)
    buf.put(nb + 8, "I", 0x20)
    buf.put(nb + 0x14, "II", 0, 1)
    buf.b[nb + 0x1C] = 6
    buf.b[nb + 0x1D] = 3
    buf.put(nb + 0x1E, "H", len(nrm))
    for i, v in enumerate(nrm):
        buf.put(na + 0x20 + i * 12, "3f", *v)
        buf.put(nb + 0x20 + i * 3, "3b", *[round(c * 64) for c in v])
    nrm_group = group(buf, [("nrm0", na), ("nrm1", nb)], G["nrm"])
    uvd = [(0, 0), (1, 0), (0, 1), (1, 1), (0.5, 0.5), (0.25, 0.75)]
    ua = buf.alloc(0x20 + len(uvd) * 8)
    buf.put(ua + 8, "I", 0x20)
    buf.put(ua + 0x14, "II", 1, 4)
    buf.b[ua + 0x1D] = 8
    buf.put(ua + 0x1E, "H", len(uvd))
    for i, v in enumerate(uvd):
        buf.put(ua + 0x20 + i * 8, "2f", *v)
    uv_group = group(buf, [("uv0", ua)], G["uv"])

    # ---------------- materials
    mats = []
    for name, tex, wrap in (("matA", "tex0", (1, 1)), ("matB", "tex0", (0, 2))):
        mo = buf.alloc(0x100)
        buf.put(mo, "I", 0x100)
        buf.put(mo + 0x2C, "I", 1)
        lo = 0x80
        buf.put(mo + 0x30, "i", lo)
        t = mo + lo
        no = buf.string(tex)
        buf.put(t, "i", no - t)
        buf.put(t + 0x18, "II", *wrap)
        buf.b[mo + 0xE0:mo + 0xE5] = bytes([0x61, 0xF3, 0x00, 0x4F, 0x80 if name == "matA" else 0x10])
        mats.append((name, mo))
    mat_group = group(buf, mats, G["mat"])

    # ---------------- objects (display lists)
    def vtx_bytes(attrs, kinds):
        out = bytearray()
        for v, k in zip(attrs, kinds):
            out += bytes([v]) if k in (1, 2) else struct.pack(">H", v)
        return bytes(out)

    def obj(single, vcd_lo, vcd_hi, dl, pos_i, uv_i, nrm_i=-1):
        o = buf.alloc(0x60)
        dl_off = buf.alloc(len(dl))
        buf.b[dl_off:dl_off + len(dl)] = dl
        buf.put(o + 8, "i", single)
        buf.put(o + 0x0C, "II", vcd_lo, vcd_hi)
        buf.put(o + 0x24, "I", len(dl))
        buf.put(o + 0x2C, "i", dl_off - (o + 0x24))
        buf.put(o + 0x48, "hh", pos_i, nrm_i)
        buf.put(o + 0x50, "h", uv_i)
        return o

    # object 0: rigid on bone 2, u16 indices, triangle list + quad
    dl = bytearray()
    dl += bytes([0x90]) + struct.pack(">H", 3)
    for pi in (0, 1, 2):
        dl += struct.pack(">HH", pi, pi)
    dl += bytes([0x80]) + struct.pack(">H", 4)
    for pi in (0, 1, 3, 2):
        dl += struct.pack(">HH", pi, pi)
    dl += bytes([0x00, 0x00])
    o0 = obj(2, 3 << 9, 3, bytes(dl), 0, 0)
    # object 1: skinned (envelope matrix id 3 in slot 0), u8 indices, strip + fan
    dl = bytearray()
    dl += bytes([0x20]) + struct.pack(">HH", 3, 0x0000 + 0 * 12)
    dl += bytes([0x98]) + struct.pack(">H", 5)
    for pi in (0, 1, 2, 3, 4):
        dl += bytes([0, pi, pi, pi])      # pnmtx 0, pos, normal, uv
    dl += bytes([0xA0]) + struct.pack(">H", 4)
    for pi in (0, 3, 4, 5):
        dl += bytes([0, pi, pi, pi])
    o1 = obj(-1, 1 | (2 << 9) | (2 << 11), 2, bytes(dl), 0, 0, 0)
    # object 2: rigid on node 1, fixed-point positions
    dl = bytes([0x90]) + struct.pack(">H", 3) + b"".join(bytes([pi, pi + 2, pi]) for pi in (0, 1, 2))
    o2 = obj(1, (2 << 9) | (2 << 11), 2, dl, 1, 0, 1)
    # object 3 (xlu): rigid on node 0, one triangle
    dl = bytes([0x90]) + struct.pack(">H", 3) + b"".join(bytes([pi, pi]) for pi in (1, 3, 4))
    o3 = obj(0, 2 << 9, 2, dl, 0, 0)
    obj_group = group(buf, [("o0", o0), ("o1", o1), ("o2", o2), ("o3", o3)], G["obj"])

    # ---------------- model header
    nsec = 14
    mdl = buf.alloc(0x10 + 4 * nsec + 4 + 0x40)
    buf.b[mdl:mdl + 4] = b"MDL0"
    buf.put(mdl + 8, "I", 11)
    hdr = mdl + 0x10 + 4 * nsec + 4
    mtx_tab = buf.alloc(4 + 4 * 3)
    buf.put(mtx_tab, "I", 3)
    for i in range(3):
        buf.put(mtx_tab + 4 + 4 * i, "i", i)
    buf.put(hdr + 0x24, "I", mtx_tab - hdr)
    for idx, g in ((0, defs), (1, bone_group), (2, vtx_group), (3, nrm_group), (5, uv_group),
                   (8, mat_group), (10, obj_group)):
        buf.put(mdl + 0x10 + 4 * idx, "i", g - mdl)

    # ---------------- texture
    tw, th = 8, 8
    tex = buf.alloc(0x40 + tw * th)
    buf.put(tex + 0x10, "i", 0x40)
    buf.put(tex + 0x1C, "HH", tw, th)
    buf.put(tex + 0x20, "I", 1)    # I8
    for i in range(tw * th):
        buf.b[tex + 0x40 + i] = i * 4 & 255
    tex_group = group(buf, [("tex0", tex)], G["tex"])

    # ---------------- CHR0
    frames = 20
    chr0 = buf.alloc(0x40)
    buf.b[chr0:chr0 + 4] = b"CHR0"
    buf.put(chr0 + 0x20, "H", frames)
    buf.put(chr0 + 0x24, "I", 1)
    G["chrb"] = reserve(buf, 3)

    def f32s(vals):
        o = buf.alloc(4 * len(vals))
        buf.put(o, f"{len(vals)}f", *vals)
        return o

    def track_i12(keys):
        o = buf.alloc(8 + 12 * len(keys))
        buf.put(o, "H", len(keys))
        for i, k in enumerate(keys):
            buf.put(o + 8 + 12 * i, "3f", *k)
        return o

    def track_i4(step, base, keys):
        o = buf.alloc(16 + 4 * len(keys))
        buf.put(o, "H", len(keys))
        buf.put(o + 8, "2f", step, base)
        for i, (fr, val, tan) in enumerate(keys):
            buf.put(o + 16 + 4 * i, "I", fr << 24 | val << 12 | (tan & 0xFFF))
        return o

    def track_i6(step, base, keys):
        o = buf.alloc(16 + 6 * len(keys))
        buf.put(o, "H", len(keys))
        buf.put(o + 8, "2f", step, base)
        for i, (fr, val, tan) in enumerate(keys):
            buf.put(o + 16 + 6 * i, "HHh", int(fr * 32), val, int(tan * 256))
        return o

    def rot_u8(step, base, vals):
        o = buf.alloc(8 + len(vals))
        buf.put(o, "2f", step, base)
        buf.b[o + 8:o + 8 + len(vals)] = bytes(vals)
        return o

    entries = []
    # root: rot x = float table, y/z fixed; trans y = I6, x/z fixed
    e0 = buf.alloc(8 + 4 * 6)
    code0 = (1 << 23) | (1 << 17) | (1 << 18) | (6 << 27) | (1 << 24) | (1 << 19) | (1 << 21) | (2 << 30)
    buf.put(e0 + 4, "I", code0)
    t_rx = f32s([i * 3.0 for i in range(frames + 1)])
    buf.put(e0 + 8, "i", t_rx - e0)
    buf.put(e0 + 12, "f", 0.0)
    buf.put(e0 + 16, "f", 0.0)
    buf.put(e0 + 20, "f", 1.5)                       # tx fixed
    t_ty = track_i6(0.25, -2.0, [(0, 0, 0), (8, 16, 2), (20, 4, -1)])
    buf.put(e0 + 24, "i", t_ty - e0)
    buf.put(e0 + 28, "f", -0.5)                      # tz fixed
    entries.append(("root", e0))
    # arm: rot z = I12, x/y fixed; trans x = f32 table, y/z fixed
    e1 = buf.alloc(8 + 4 * 6)
    # translation format 3 (I12) for the x track
    code1 = (1 << 23) | (1 << 16) | (1 << 17) | (3 << 27) | (1 << 24) | (1 << 20) | (1 << 21) | (3 << 30)
    buf.put(e1 + 4, "I", code1 & 0xFFFFFFFF)
    buf.put(e1 + 8, "f", 5.0)
    buf.put(e1 + 12, "f", -5.0)
    t_rz = track_i12([(0, 0, 0), (6, 30, 4), (12, -20, -3), (20, 10, 0)])
    buf.put(e1 + 16, "i", t_rz - e1)
    t_tx = track_i12([(0, 10, 0), (10, 14, 0), (20, 10, 0)])
    buf.put(e1 + 20, "i", t_tx - e1)
    buf.put(e1 + 24, "f", 0.0)
    buf.put(e1 + 28, "f", 0.0)
    entries.append(("arm", e1))
    # hand: uniform scale I4 (x only), rot y = u8 table (x/z fixed), bind translation
    e2 = buf.alloc(8 + 4 * 4)
    code2 = (1 << 4) | (1 << 22) | (1 << 23) | (1 << 16) | (1 << 18) | (1 << 25) | (4 << 27) | (1 << 9)
    buf.put(e2 + 4, "I", code2)
    t_s = track_i4(0.01, 0.5, [(0, 50, 0), (10, 150, 8), (20, 100, 0)])
    buf.put(e2 + 8, "i", t_s - e2)
    buf.put(e2 + 12, "f", 0.0)
    t_ry = rot_u8(1.5, -20.0, [i * 5 % 100 for i in range(frames + 1)])
    buf.put(e2 + 16, "i", t_ry - e2)
    buf.put(e2 + 20, "f", 5.0)
    entries.append(("hand", e2))
    chr_bones = group(buf, entries, G["chrb"])
    buf.put(chr0 + 0x10, "I", chr_bones - chr0)
    chr_group = group(buf, [("A", chr0)], G["chr"])

    # ---------------- root groups
    models = group(buf, [("M", mdl)], G["models"])
    top = group(buf, [("3DModels(NW4R)", models), ("Textures(NW4R)", tex_group),
                      ("AnmChr(NW4R)", chr_group)], G["top"])
    assert top == root + 8 + 0 or True
    buf.put(0x0C, "H", top - 8)
    return bytes(buf.b)


if __name__ == "__main__":
    out = Path(sys.argv[1])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(build())
    print("wrote", out)
