#!/usr/bin/env python3
"""
course.py — dump an NSMBWii course script and its bgdat layer files.

Layout (Jake's steer, 2026-12-16, cross-checked against 01-01.arc):

course*.bin (the "course script"):
    A table of 14 big-endian u32 (offset, size) pairs describing blocks:
        block 0   tileset names, 32-byte name slots (Pa0_*, Pa1_*, Pa2_*)
        block 8   0xFFFFFFFF sentinel + object type-id table
        block 10  zone / entrance records
        other blocks: course config (parsed incrementally, see FORMAT.md)

course*_bgdatL*.bin (tile placement, one file per layer):
    10-byte big-endian records: u16 type, u16 x, u16 y, u16 w, u16 h
    terminated by a record whose type == 0xFFFF.
    type: bits 12-15 = tileset slot (index into the course's tileset names),
          bits 0-11  = object number inside that tileset's BG_unt definitions.

Usage:
    python3 tools/course.py [path/to/NN-NN.arc]     (default: 01-01.arc)
"""

import struct
import sys

from u8 import read_archive

DEFAULT_ARC = "extracted/files/Stage/01-01.arc"
BLOCK_COUNT = 14
SENTINEL = 0xFFFFFFFF


def parse_block_table(d):
    """Return the list of (offset, size) block entries, or None if short."""
    need = BLOCK_COUNT * 8
    if len(d) < need:
        return None
    flat = struct.unpack_from(f">{BLOCK_COUNT * 2}I", d, 0)
    return [(flat[i], flat[i + 1]) for i in range(0, len(flat), 2)]


def parse_bgdat(d):
    """Return (records, terminated). records = list of (type, x, y, w, h)."""
    records = []
    off = 0
    terminated = False
    while off + 2 <= len(d):
        (rtype,) = struct.unpack_from(">H", d, off)
        if rtype == 0xFFFF:
            terminated = True
            break
        if off + 10 > len(d):
            break  # truncated record
        rec = struct.unpack_from(">5H", d, off)
        records.append(rec)
        off += 10
    return records, terminated


# Background scroll rates, by the index stored in a course (Reggie's table).
# 1.0 moves with the course, 0 stays still on the screen.
BG_RATES = [0.0, 0.125, 0.25, 0.375, 0.5, 0.625, 0.75, 0.875, 1.0, 0.0, 1.2, 1.5, 2.0, 4.0]
BG_NONE = 0xFFFF
BG_EMPTY = 0x000A   # the id the editor writes for "no background"


# How much of a camera zoom a layer follows, by its index.
BG_ZOOM = [1.0, 0.75, 0.5, 0.25]


def parse_backgrounds(d, block):
    """Block 4 (bgA, near) or 5 (bgB, far): {entry id: (models, x rate, y rate, x, y, zoom)}.

    24-byte records: u8 id at 1, s16 x/y scroll index at 2/4, s16 y and x offset at
    6/8, three u16 model ids (top, middle and bottom row) at 10/12/14, u16 zoom at 18."""
    off, size = struct.unpack_from(">II", d, block * 8)
    out = {}

    def rate(k):
        return BG_RATES[k] if 0 <= k < len(BG_RATES) else 0.0
    for i in range(off, off + size - 23, 24):
        xi, yi, y, x = struct.unpack_from(">hhhh", d, i + 2)
        models = struct.unpack_from(">HHH", d, i + 10)
        zoom, = struct.unpack_from(">H", d, i + 18)
        out.setdefault(d[i + 1], (models, rate(xi), rate(yi), x, y, BG_ZOOM[zoom] if zoom < 4 else 0.0))
    return out


def zone_backgrounds(d):
    """For each zone (block 9), its (bgA, bgB) as parse_backgrounds gives them."""
    a, b = parse_backgrounds(d, 4), parse_backgrounds(d, 5)
    none = ((BG_NONE,) * 3, 0.0, 0.0, 0, 0, 1.0)
    off, size = struct.unpack_from(">II", d, 9 * 8)
    return [(a.get(d[i + 18], none), b.get(d[i + 19], none))
            for i in range(off, off + size - 23, 24)]


# The scenes of Env_course.arc, by a zone's theme number (table at 0x80a5035c).
SCENES = ("Main Chika Water Fire Sabaku Kaigan Daishizen YukiDay Sora Iwaba Toride Shiro Obake KurayamiChika "
          "ObakeOut Shinkai SabakuChika KoriChika Fire2 Koopa Fire3 KumoriSora Toride2").split()
CAMERA_Z, LAYER_Z = 10000, (-7000, -8000)     # the game's camera, bgA and bgB


def zone_themes(d):
    off, size = struct.unpack_from(">II", d, 9 * 8)
    return [struct.unpack_from(">H", d, i + 8)[0] for i in range(off, off + size - 23, 24)]


def read_fog(env_arc):
    """{theme: (start, end, (r, g, b))}: fog 1 of each scene, the haze over far scenery.
    Depths are measured from the camera; nothing before start, only the colour at end."""
    arc, blob = read_archive(env_arc)
    out = {}
    for t, n, a, size in arc.nodes:
        name = n[:-len("Scene.bfog")]
        if t == "file" and n.endswith("Scene.bfog") and name in SCENES and size >= 0x74:
            e = a + 0x14 + 0x30
            start, end = struct.unpack_from(">ff", blob, e + 0x10)
            if end > start:
                out[SCENES.index(name)] = (start, end, tuple(blob[e + 0x20:e + 0x23]))
    return out


def layer_fog(fog, theme, layer):
    """What a background layer (0 bgA, 1 bgB) gets: model depths (z) where the haze
    starts and where it is complete, and its colour. All 0 without."""
    if theme not in fog:
        return 0, 0, (0, 0, 0)
    start, end, rgb = fog[theme]
    base = CAMERA_Z - LAYER_Z[layer]
    return round(base - start), round(base - end), rgb


def shown_model(models):
    """The first model that is not the empty one."""
    return next((m for m in models if m not in (0, BG_EMPTY)), BG_NONE)


def slot_of(type_val):
    return (type_val >> 12) & 0xF


def obj_of(type_val):
    return type_val & 0x0FFF


def hexdump(d, limit=64):
    lines = []
    for off in range(0, min(len(d), limit), 16):
        row = d[off:off + 16]
        hexs = " ".join(f"{b:02x}" for b in row)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in row)
        lines.append(f"    {off:04x}  {hexs:<48}  {asc}")
    if len(d) > limit:
        lines.append(f"    ... ({len(d) - limit} more bytes)")
    return "\n".join(lines)


def main():
    arc_path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ARC
    arc, blob = read_archive(arc_path)
    print(f"== {arc_path}")

    course = arc.get("course1.bin")
    if course is None:
        print("no course1.bin in this archive")
        return 1
    d = course.read(blob)
    print(f"course1.bin: {len(d)} bytes")

    table = parse_block_table(d)
    if table is None:
        print("block table too short?!")
        return 1
    print(f"block table ({BLOCK_COUNT} entries):")
    names = []
    for i, (off, size) in enumerate(table):
        tag = ""
        if i == 0:
            tag = "  <- tileset names"
        elif i == 8:
            tag = "  <- type-id table"
        elif i == 10:
            tag = "  <- zones/entrances"
        print(f"  block {i:2d}: offset={off:#06x} size={size:#06x}{tag}")
        if 0 < off <= len(d):
            blk = d[off:off + size]
            if i == 0:
                # 32-byte name slots until a zero slot or end
                for s in range(0, size, 32):
                    slot = blk[s:s + 32]
                    nm = slot.split(b"\x00")[0].decode("ascii", "replace")
                    names.append(nm)
                    if nm:
                        print(f"      slot {s // 32}: {nm}")
            else:
                print(hexdump(blk))
    print("tileset names:", names)

    # block 8: object type-id table — u16 ids at a 4-byte stride
    if table[8][1] >= 4:
        off8, sz8 = table[8]
        blk = d[off8:off8 + sz8]
        ids = []
        for o in range(0, sz8 - 1, 4):
            (v, pad) = struct.unpack_from(">HH", blk, o)
            ids.append(v)
        print(f"block 8: {len(ids)} object type ids (u16, 4-byte stride):",
              [hex(v) for v in ids])

    # bgdat layers
    for fname, _, _ in sorted(arc.files()):
        if "_bgdat" not in fname:
            continue
        ld = arc.get(fname).read(blob)
        recs, term = parse_bgdat(ld)
        print(f"\n== {fname}: {len(ld)} bytes, {len(recs)} records, "
              f"terminated={term}")
        slots = {}
        for t, x, y, w, h in recs:
            slots[slot_of(t)] = slots.get(slot_of(t), 0) + 1
        print("   tileset slot counts:", {names[s] if s < len(names) else s: c
                                           for s, c in sorted(slots.items())})
        for t, x, y, w, h in recs[:20]:
            print(f"   type={t:#06x} slot={slot_of(t)} obj={obj_of(t):#05x} "
                  f"x={x} y={y} w={w} h={h}")
        if len(recs) > 20:
            print(f"   ... {len(recs) - 20} more")
    return 0


if __name__ == "__main__":
    sys.exit(main())