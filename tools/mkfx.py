#!/usr/bin/env python3
"""The game's particle effects (Effect/*.breff, *.breft): smoke, sparkles, fireworks.

The game moves every puff itself. Here that is done once, at build time, and written as
the pictures to draw in each frame, so that the 3DS has next to nothing to work out.

    mkfx.py <Effect folder> <output .fx> <atlas .png> [course]     # the story scenes', or the courses'
"""
import math
import random
import struct
import sys
import zlib

import numpy as np
from PIL import Image

from brres import decode_tex0

# The scenes ask for an effect by its number here (table of names in the program).
SCENE = ["Wm_dm_" + n for n in (
    "landsmoke cream01 cream02 bosslandsmoke mrlandsmoke fireworks cannonsmoke01 cannonsmoke02 "
    "castlelandsmoke presentopen itemsmoke gondolasmoke koopasmoke koopaturnover mortonlandsmoke "
    "ludwiglandsmoke wndylandsmoke larylandsmoke castlebreak falldust downlandsmoke01 downlandsmoke02").split()]
# The courses' own, in the order of source/bits.h
COURSE = ["Wm_" + n for n in (
    "ob_coinkira ob_fireworks_y ob_fireworks_b ob_fireworks_g ob_fireworks_p ob_fireworks_k ob_fireworks_1up "
    "ob_fireworks_star mr_flaggetkira_s mr_flaggetkira ob_flagget mr_landsmoke_s mr_landsmoke mr_brakesmoke "
    "mr_wallkick_s_r mr_wallkick_s_l mr_kickhit en_hit en_burst_s en_burst_m mr_fireball_hit mr_vshipattack "
    "ob_itemget ob_bluecoinkira ob_redcoinkira mr_watersplash en_landsmoke_s mr_1upkira "
    "mg_panelopen mg_itemget_kn mg_itemget_mm mg_itemget_fl mg_itemget_if mg_itemget_pn mg_itemget_pr mg_itemget_st "
    "mg_panelmiss mg_panelmiss02 mg_panelperfect mg_balloonburst ob_treasurebox "
    "mr_fireball_a mr_fireball_b en_firebar en_firebros_fire_a en_firebros_fire_b "
    "ig_magicattack la_magicattack lu_magicattack mo_magicattack ro_magicattack ka_magicattack ko_fireattack jr_fireattack "
    "mr_iceball_a mr_iceball_b ob_icehit ob_icemisshit ob_icebreak ob_icethaw mr_spindepart "
    "ob_eggbreak_gr").split()]
BOSSES = ["iggy", "larry", "ludwig", "morton", "roy", "kameck", "koopa", "jr"]     # a file for each of these
LOOPS = {n for n in COURSE if n.endswith("attack") and "vship" not in n}
LOOP = 44                # frames after which a shot looks the same again
CELL, ACROSS, SIDE = 64, 8, 512
STEP = 2                 # one picture for every two frames
S = struct.unpack_from


def files_in(d, extra=0):
    """{name: bytes} of a REFF or REFT file (extra: bytes past the size it gives)."""
    t = 0x18 + S(">I", d, 0x18)[0]
    out, o = {}, t + 8
    for _ in range(S(">H", d, t + 4)[0]):
        n = S(">H", d, o)[0]
        at, size = S(">II", d, o + 2 + n)
        out[d[o + 2:o + 2 + n].split(b"\0")[0].decode()] = d[t + at:t + at + size + extra]
        o += n + 10
    return out


# ---------------------------------------------------------------- curves
WIDTH = {0: 3, 3: 1, 4: 3, 7: 1, 8: 3, 11: 1, 12: 3, 15: 1, 16: 2, 24: 2, 32: 3, 52: 2}


class Curve:
    """A value of a particle over its life."""
    def __init__(self, t):
        self.kind, self.type, self.on, self.flags = t[1], t[2], t[3], t[4]
        self.len = max(S(">H", t, 8)[0], 1)
        sizes = S(">5I", t, 12)
        o, parts = 0x20, []
        for z in sizes:
            parts.append(t[o:o + z])
            o += z
        key, rng, rnd, names, self.info = parts
        self.names, self.keys, self.baked = [], [], None
        if names:
            n = S(">H", names, 0)[0]
            o = 4 + 4 * n
            for _ in range(n):
                z = S(">H", names, o)[0]
                self.names.append(names[o + 2:o + 2 + z].split(b"\0")[0].decode())
                o += 2 + z
        if self.type == 7 or not key:
            return
        self.comps = [i for i in range(3) if self.on >> i & 1]
        self.floats = self.type in (3, 6)
        n = S(">H", key, 0)[0]
        width = {4: 4, 5: 12}.get(self.type) or (4 * len(self.comps) if self.floats else len(self.comps) + len(self.comps) % 2)
        if 4 + n * (12 + width) > len(key) or n == 0 or n * (12 + width) + 8 <= len(key):
            z = 4 if self.floats else 1
            w = z * len(self.comps)
            self.baked = [self._value(key, w * f) for f in range(len(key) // w)]
            return
        several = len(self.comps)          # to pick from; here whole numbers take two bytes each
        w = several * (4 if self.floats else 2)
        self.rnd = [self._value(rnd, 4 + i * w) if self.floats else list(S(">%dH" % several, rnd, 4 + i * w))
                    for i in range(S(">H", rnd, 0)[0]) if 4 + (i + 1) * w <= len(rnd)] if len(rnd) >= 4 else []
        self.rng = []
        if rng:
            m = S(">H", rng, 0)[0]
            for i in range(m):
                if self.floats:
                    self.rng.append([S(">2f", rng, 4 + 8 * len(self.comps) * i + 8 * c) for c in range(len(self.comps))])
                else:
                    self.rng.append(S(">HH", rng, 4 + 4 * i))
        for i in range(n):
            o = 4 + i * (12 + width)
            frame, how = S(">HB", key, o)
            if self.type == 4:
                v = S(">I", key, o + 12)[0]
            elif self.type == 5:
                v = key[o + 12:o + 24]
            else:
                v = S(">H", key, o + 12)[0] if how else self._value(key, o + 12)
            self.keys.append((frame, how, v, key[o + 4:o + 12]))

    def _value(self, d, o):
        n = len(self.comps)
        return list(S(">%df" % n, d, o)) if self.floats else list(d[o:o + n])

    def drawn(self, rand):
        """This particle's own keys: what is left to chance is decided."""
        out = []
        for frame, how, v, ease in self.keys:
            if self.type not in (4, 5) and how == 1:
                r = rand.random() * 65536
                many = [rand.random() * 65536 for _ in range(3)] if not self.flags & 4 else [r] * 3
                v = [a + b * many[i] for i, (a, b) in enumerate(self.rng[v if v < len(self.rng) else 0])]
            elif self.type not in (4, 5) and how == 2 and self.rnd:
                v = rand.choice(self.rnd)
            elif self.type == 4 and how == 1:
                v = rand.randrange(len(self.names))
            out.append((frame, v, ease))
        return out

    def at(self, keys, age):
        if self.baked is not None:
            return self.baked[min(age, len(self.baked) - 1)]
        if self.flags & 0x20:
            age %= self.len
        i = max([k for k, q in enumerate(keys) if q[0] <= age], default=0)
        f0, v0, ease = keys[i]
        if i + 1 == len(keys) or self.type == 4:
            return v0
        f1, v1 = keys[i + 1][:2]
        t = (age - f0) / max(f1 - f0, 1)
        out = []
        for c in range(len(v0)):
            u = 0 if ease[c] == 2 else t * t * (3 - 2 * t) if ease[c] == 1 else t
            out.append(v0[c] + (v1[c] - v0[c]) * u)
        return out


# ---------------------------------------------------------------- emitters
def turn(rx, ry, rz):
    cx, sx, cy, sy, cz, sz = (g(a) for a in (rx, ry, rz) for g in (math.cos, math.sin))
    return (np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]) @ np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
            @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]]))


UP = np.array([0.0, 1.0, 0.0])


class Emitter:
    def __init__(self, d):
        b = 8
        self.shape, self.flags, self.life, self.plife = d[b + 7], S(">I", d, b + 4)[0], *S(">HH", d, b + 8)
        self.life_rnd = S(">b", d, b + 12)[0]
        self.count, self.start, self.past, self.gap = S(">fHHH", d, b + 0x10)
        self.par = S(">6f", d, b + 0x1C)
        self.div, self.v_rnd = S(">Hb", d, b + 0x34)
        (self.v_out, self.v_up, self.v_any, self.v_normal, _, self.v_way, _) = S(">7f", d, b + 0x38)
        self.way = turn(*S(">3f", d, b + 0x54)) @ UP
        self.scale, self.move = (np.array(S(">3f", d, b + o)) for o in (0x60, 0x78))
        self.turn = turn(*S(">3f", d, b + 0x6C))
        ds = b + 0x94
        self.hidden = S(">H", d, ds)[0] & 0x400       # only starts others
        self.layers = 2 if d[ds + 5] == 3 else 1
        self.add = d[ds + 0x5E] == 1
        self.times = self.layers == 2 and d[ds + 20:ds + 24] == b"\x0f\x06\x00\x0f"   # one picture through the other
        self.pivot = S(">b", d, ds + 0xAA)[0]
        self.type, self.axis = d[ds + 0xAC], d[ds + 0xAF]
        p = 0x158
        self.col = [list(d[p + 4 * i:p + 4 * i + 4]) for i in range(4)]
        self.size, self.pscale = S(">2f", d, p + 16), S(">2f", d, p + 24)
        self.rot = S(">f", d, p + 40)[0]
        self.tscale = S(">6f", d, p + 44)
        self.wrap = S(">H", d, p + 0x74)[0]
        self.rot_rnd, self.rot_off = S(">b", d, p + 0x7B)[0], S(">f", d, p + 0x84)[0]
        o, self.tex = p + 0x88, []
        for _ in range(3):
            n = S(">H", d, o)[0]
            self.tex.append(d[o + 2:o + 2 + n].split(b"\0")[0].decode())
            o += 2 + n
        o = p + S(">I", d, 0x154)[0]
        self.curves = []
        n = S(">H", d, o)[0]
        at = o + 4 + 4 * n
        sizes = S(">%dI" % n, d, at)
        at += 4 * n
        m = S(">H", d, at)[0]
        at += 4 + 8 * m
        for z in sizes:
            self.curves.append(Curve(d[at:at + z]))
            at += z


class Effect:
    """Everything one effect draws: frames[f] = [(z, x, y, rot, sx, sy, add, wrap, tex, primary, secondary)]"""
    def __init__(self, emitters, name):
        self.em, self.rand, self.frames, self.ribbons = emitters, random.Random(zlib.crc32(name.encode())), {}, []
        self.loop = name in LOOPS
        self.run(name, 0, np.eye(3), np.zeros(3), 0)
        for r in self.ribbons:
            self.ribbon(*r)
        if self.loop:                      # what is still there when it starts over belongs to the start
            once, self.frames = self.frames, {}
            for f, puffs in once.items():
                self.frames.setdefault(f % (LOOP // STEP), []).extend(puffs)

    def emit(self, e, i, n):
        """Where a particle starts, and which way is out."""
        r = self.rand
        if e.shape == 0:
            a0, a1 = e.par[2], e.par[3]
            full = a1 - a0 > 6.2
            part = i / (n if full else max(n - 1, 1)) if e.flags & 0x20000 else r.random()
            a = a0 + (a1 - a0) * part
            inner = e.par[1] / 100
            out = np.array([math.sin(a), 0, math.cos(a)])
            return out * np.array([e.par[0], 0, e.par[4]]) * (inner + (1 - inner) * math.sqrt(r.random())), out, UP
        if e.shape == 1:
            return np.array([(r.random() - 0.5) * e.par[0], 0, 0]), np.zeros(3), UP
        if e.shape == 8:
            z, a = r.uniform(-1, 1), r.uniform(0, 6.283)
            out = np.array([math.sqrt(1 - z * z) * math.sin(a), z, math.sqrt(1 - z * z) * math.cos(a)])
            return out * e.par[0], out, out
        return np.zeros(3), np.zeros(3), UP

    def any_way(self):
        v = np.array([self.rand.gauss(0, 1) for _ in range(3)])
        return v / max(np.linalg.norm(v), 1e-6)

    def run(self, name, t0, turned, origin, depth, carried=None):
        e = self.em.get(name)
        if e is None or depth > 6:
            return
        r = self.rand
        m = turned @ e.turn @ np.diag(e.scale)
        origin = origin + turned @ e.move
        stop = min(e.life, e.past) if e.past else e.life
        if stop > 600:                     # goes on until it is told to stop: one puff's worth
            stop = LOOP if self.loop else 16 if e.plife == 1 and any(c.kind == 104 and c.type == 4 for c in e.curves) else 1
        # (one that gives off less than a whole one each frame: the first comes at once)
        owed, born = max(1.0 - e.count * max(e.div, 1), 0.0) if stop == 1 and e.life > 600 else 0.0, []
        for f in range(max(stop, 1)):
            if e.gap and f % (e.gap + 1):
                continue
            owed += e.count * max(e.div, 1)
            n, owed = int(owed + 1e-4), owed - int(owed + 1e-4)
            for i in range(n):
                pos, out, normal = self.emit(e, i, n)
                v = out * e.v_out + UP * e.v_up + self.any_way() * e.v_any + normal * e.v_normal + e.way * e.v_way
                v = v * (1 - r.random() * e.v_rnd / 100)
                if carried is not None:
                    v = v + np.linalg.solve(m, carried)
                born.append(self.live(e, t0 + e.start + f, pos, v, m, origin, depth))
        return born

    def live(self, e, t, pos, v, m, origin, depth):
        r = self.rand
        life = max(1, int(e.plife * (1 - r.random() * e.life_rnd / 100)))
        spin = e.rot + e.rot_off * (1 - r.random() * e.rot_rnd / 100)
        size, scale, col = list(e.size), list(e.pscale), [list(c) for c in e.col]
        tex, tscale = e.tex[0], e.tscale[2]
        mine = [(c, c.drawn(r)) for c in e.curves if c.type != 7]
        track = []
        for age in range(life):
            for c in e.curves:
                if c.type != 7:
                    continue
                if c.kind == 0:                        # a pull
                    power, *way = S(">4f", c.info, 4)
                    v = v + turn(*way) @ UP * power
                elif c.kind == 1:                      # the air
                    v = v * S(">f", c.info, 4)[0]
                elif c.kind == 7:                      # gusts
                    every, power = S(">H", c.info, 2)[0], S(">f", c.info, 4)[0]
                    if age % max(every, 1) == 0:
                        v = v + self.any_way() * power
                elif c.kind == 6:                      # in circles
                    a, *way = S(">4f", c.info, 4)
                    k = turn(*way) @ UP
                    v = v * math.cos(a) + np.cross(k, v) * math.sin(a) + k * (k @ v) * (1 - math.cos(a))
            if age:
                pos = pos + v
            for c, keys in mine:
                if c.type == 5:
                    for frame, key, _ in keys:
                        now = age % c.len == frame if c.flags & 0x20 else age == frame
                        if now:
                            child = c.names[S(">H", key, 10)[0]]
                            got = self.run(child, t + age, m, origin + m @ pos, depth + 1,
                                           m @ v * S(">h", key, 0)[0] / 100)
                            if got and self.em[child].type in (5, 6):
                                if age == 0 or not self.ribbons or self.ribbons[-1][0] is not keys:
                                    self.ribbons.append((keys, self.em[child], []))
                                self.ribbons[-1][2].append(got[0])
                    continue
                x = c.at(keys, age)
                if c.type == 4:
                    if c.kind == 104 and c.names:
                        tex = c.names[x if x < len(c.names) else 0]
                    continue
                into = {0: col[0], 4: col[1], 8: col[2], 12: col[3]}.get(c.kind)
                for i, k in enumerate(c.comps):
                    if into is not None:
                        into[k] = x[i]
                    elif c.kind in (3, 7, 11, 15):
                        col[c.kind // 4][3] = x[0]
                    elif c.kind == 16:
                        size[k] = x[i]
                    elif c.kind == 24:
                        scale[k] = x[i]
                    elif c.kind == 32 and k == 2:
                        spin = e.rot_off + x[i]
                    elif c.kind == 52:
                        tscale = x[i]
            grow = np.linalg.norm(m[:, 0]), np.linalg.norm(m[:, 1])
            at = origin + m @ pos
            sx, sy, rot = size[0] * scale[0] * grow[0], size[1] * scale[1] * grow[1], spin
            if e.type == 4 and e.axis == 1:            # lies along its way
                w = m @ v
                rot = math.atan2(w[1], w[0]) - math.pi / 2
                far = min(np.hypot(w[0], w[1]) / max(np.linalg.norm(w), 1e-6), 1)
                sy *= max(far, 0.05)
            if e.type in (5, 6):
                track.append((t + age, at.copy()))
                continue
            if e.hidden:
                continue
            if e.pivot:
                at = at - np.array([0, sy * e.pivot / 100, 0])
            if e.times and tex and e.tex[1]:
                self.put(t + age, at, rot, sx, sy, e.add, e.wrap & 3, tex + "*" + e.tex[1], col[0], col[1])
                continue
            self.put(t + age, at, rot, sx, sy, e.add, e.wrap & 3, tex, col[0], col[1])
            if e.layers == 2:
                self.put(t + age, at, rot, sx / max(tscale, 1), sy / max(tscale, 1), True, e.wrap >> 4 & 3, e.tex[1], col[2], col[3])
        return track

    def ribbon(self, _, e, parts):
        """A paper streamer: its joints fly on their own, with paper between them."""
        paths = [dict(p) for p in parts if p]
        if not paths:
            return
        for f in range(min(min(p) for p in paths), max(max(p) for p in paths) + 1):
            joints = [p[f] for p in paths if f in p]
            for i, (a, b) in enumerate(zip(joints, joints[1:])):
                d = b - a
                n = float(np.hypot(d[0], d[1]))
                shade = 255 if i // 2 & 1 else 90
                self.put(f, (a + b) / 2, math.atan2(d[1], d[0]), n / 2 + 0.5, e.size[0] / 2, False, 0, "", [255, shade, shade, 255], [255, shade, shade, 0])

    def put(self, f, at, rot, sx, sy, add, wrap, tex, a, b):
        if a[3] < 1 or sx * sy < 0.05 or f % STEP:
            return
        out = self.frames.setdefault(f // STEP, [])
        if wrap != 2:
            out.append((at[2], at[0], at[1], rot, sx, sy, add, 0, tex, tuple(a), tuple(b)))
            return
        # a quarter of the picture, mirrored to the other three
        c, s = math.cos(rot), math.sin(rot)
        for flip in range(4):
            dx, dy = (1 if flip & 1 else -1) * sx / 2, (-1 if flip & 2 else 1) * sy / 2
            out.append((at[2], at[0] + dx * c - dy * s, at[1] + dx * s + dy * c, rot, sx / 2, sy / 2, add, flip, tex, tuple(a), tuple(b)))


# ---------------------------------------------------------------- output
def main():
    folder, out, png = sys.argv[1:4]
    course = "course" in sys.argv[4:]
    wanted, file = (COURSE, "effect_wnmario") if course else (SCENE, "effect_wnmario_demo")
    em, pics = {}, {}
    for f in [file] + ["effect_wnmario_" + n for n in ["mg"] + BOSSES] * course:     # (mg: the Toad houses')
        with open(f"{folder}/{f}.breff", "rb") as d:
            em.update((k, Emitter(v)) for k, v in files_in(d.read()).items())
        with open(f"{folder}/{f}.breft", "rb") as d:
            pics.update(files_in(d.read(), 0x40))        # a picture's size leaves out its header
    # the pictures, each in a cell of its own; the last cell is plain white
    effects = [Effect(em, name) for name in wanted]
    used = {q[8] for fx in effects for f in fx.frames.values() for q in f}
    names = [n for n in pics if not n.startswith("#") and "ind" not in n and (n in used or not course)]
    def picture(n):
        w, h = S(">HH", pics[n], 4)
        head = struct.pack(">16xi8xHHI", 0x40, w, h, pics[n][12]).ljust(0x40, b"\0")
        return np.array(Image.fromarray(decode_tex0(head + pics[n][0x40:], 0)[2]).resize((CELL, CELL), Image.BILINEAR))

    made = {}
    for n in sorted(n for n in used if "*" in n):
        a, b = n.split("*")
        if a in pics and b in pics:
            made[n] = (picture(a).astype(int) * picture(b) // 255).astype(np.uint8)
            pics[n] = b"\0" * 4 + n.encode()          # (its own, for the names below)
            names.append(n)
    # several bosses' files hold the same picture under names of their own: one cell is enough
    first_of, same = {}, {}
    for n in names:
        same[n] = first_of.setdefault(pics[n][4:], n)
    names = [n for n in names if same[n] == n]
    down = ACROSS * (2 if len(names) > ACROSS * ACROSS - 1 else 1)
    if len(names) > ACROSS * down - 1:
        print(f"{len(names)} pictures do not fit the sheet")
        names = names[:ACROSS * down - 1]
    atlas = np.zeros((CELL * down, SIDE, 4), np.uint8)
    for i, n in enumerate(names):
        im = made[n] if n in made else picture(n)
        atlas[i // ACROSS * CELL:i // ACROSS * CELL + CELL, i % ACROSS * CELL:i % ACROSS * CELL + CELL] = im
    atlas[-CELL:, -CELL:] = 255
    Image.fromarray(atlas).save(png)

    clip = lambda v, lo, hi: max(lo, min(hi, int(round(v))))
    body, index = b"", []
    for fx in effects:
        n = max(fx.frames, default=-1) + 1
        at, starts = len(body) // 24, []
        for f in range(n):
            starts.append(len(body) // 24)
            for z, x, y, rot, sx, sy, add, flip, tex, a, b in sorted(fx.frames.get(f, []), key=lambda q: q[0]):
                tex = same.get(tex, tex)
                cell = names.index(tex) if tex in names else ACROSS * down - 1
                body += struct.pack("<hhhhHHBBH4B4B", *(clip(v * 16, -32767, 32767) for v in (x, y, z)),
                                    clip(math.remainder(rot, 2 * math.pi) * 10000, -32767, 32767), clip(sx * 16, 0, 65535), clip(sy * 16, 0, 65535),
                                    cell, add | flip << 1, 0, *(clip(v, 0, 255) for v in a), *(clip(v, 0, 255) for v in b))
        index.append((starts + [len(body) // 24], n))
    head = struct.pack("<4sHH", b"NFX1", len(wanted), STEP)
    first = 0
    for starts, n in index:
        head += struct.pack("<HH", first, n)
        first += n + 1
    head += b"".join(struct.pack("<%dI" % len(s), *s) for s, _ in index)
    with open(out, "wb") as f:
        f.write(head + body)
    if "-v" in sys.argv:
        for name, (s, n) in zip(wanted, index):
            print("%-22s %3d pictures, %5d puffs, at most %d" % (name, n, s[-1] - s[0], max((b - a for a, b in zip(s, s[1:])), default=0)))
        print(len(head) + len(body), "bytes")


if __name__ == "__main__":
    main()
