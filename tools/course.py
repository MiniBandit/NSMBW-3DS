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