#!/usr/bin/env python3
"""Builds tiny synthetic BRLYT / BRLAN / BRFNT files in the NW4R layout the
runtime reader expects (field offsets as in the retail files), so the C
parsers in source/lytcore.c can be unit-tested without the game disc.

Usage: make_lyt_samples.py OUTDIR
"""
import os
import struct
import sys


def pad4(b):
    return b + b"\0" * (-len(b) % 4)


def section(tag, body):
    body = pad4(body)
    return tag + struct.pack(">I", len(body) + 8) + body


def file_(magic, sections, ver=8):
    body = b"".join(sections)
    return magic + struct.pack(">HHIHH", 0xFEFF, ver, 16 + len(body), 16, len(sections)) + body


def nm(s, n):
    return s.encode().ljust(n, b"\0")


def name_table(names):
    """txl1 / fnl1 body: count, pad, (offset, 0) pairs, then the strings."""
    tab = struct.pack(">HH", len(names), 0)
    pool = b""
    base = len(names) * 8
    ent = b""
    for n in names:
        ent += struct.pack(">II", base + len(pool), 0)
        pool += n.encode() + b"\0"
    return tab + ent + pool


def pan_head(flags, origin, alpha, name, t=(0, 0, 0), r=(0, 0, 0), s=(1, 1), size=(100, 50)):
    return (bytes([flags, origin, alpha, 0]) + nm(name, 16) + nm("", 8) +
            struct.pack(">3f3f2f2f", *t, *r, *s, *size))


def material(name, black, white, texmaps, srts, blend=None):
    flags = len(texmaps) | (len(srts) << 4)
    if blend:
        flags |= 1 << 24
    m = nm(name, 20)
    m += struct.pack(">12h", *black, *white, 0, 0, 0, 0)
    m += bytes(16)
    m += struct.pack(">I", flags)
    for tex, ws, wt in texmaps:
        m += struct.pack(">HBB", tex, ws, wt)
    for srt in srts:
        m += struct.pack(">5f", *srt)
    if blend:
        m += bytes(blend)
    return m


def make_brlyt():
    secs = [section(b"lyt1", struct.pack(">B3xff", 1, 608.0, 456.0))]
    secs.append(section(b"txl1", name_table(["a.tpl", "b.tpl"])))
    secs.append(section(b"fnl1", name_table(["test.brfnt"])))
    m0 = material("mat_pic", (0, 0, 0, 0), (255, 255, 255, 255), [(0, 1, 1)], [(0.25, 0, 0, 1, 1)])
    m1 = material("mat_txt", (0, 0, 0, 0), (255, 255, 0, 255), [], [], blend=(1, 4, 1, 3))
    mats = [m0, m1]
    # mat1: count, pad, offsets relative to the section start (8 header + 4 + 4n)
    off = 8 + 4 + 4 * len(mats)
    tab = struct.pack(">HH", len(mats), 0)
    body = b""
    for m in mats:
        tab += struct.pack(">I", off + len(body))
        body += pad4(m)
    secs.append(section(b"mat1", tab + body))
    # root pane, then a group of children
    secs.append(section(b"pan1", pan_head(3, 4, 255, "RootPane", size=(608, 456))))
    secs.append(section(b"pas1", b""))
    pic = pan_head(3, 4, 200, "P_pic", t=(10, -20, 0), size=(64, 32))
    pic += bytes([255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 128])
    pic += struct.pack(">HBx", 0, 1) + struct.pack(">8f", 0, 0, 1, 0, 0, 1, 1, 1)
    secs.append(section(b"pic1", pic))
    txt = pan_head(3, 4, 255, "T_coin", t=(0, 40, 0), size=(120, 24))
    text = "x12\n34".encode("utf-16-be") + b"\0\0"
    txt_fixed = struct.pack(">HHHH", 64, len("x12\n34") * 2, 1, 0) + bytes([4, 1]) + b"\0\0"
    txt_fixed += struct.pack(">I", 0x74)   # text offset from the section start
    txt_fixed += bytes([255, 255, 255, 255, 0, 0, 0, 255])
    txt_fixed += struct.pack(">4f", 10.0, 20.0, 1.0, 2.0)
    secs.append(section(b"txt1", txt + txt_fixed + text.ljust(64, b"\0")))
    # window with 8 frames
    content = bytes([255] * 16) + struct.pack(">HBx", 1, 0)
    wnd2 = pan_head(3, 4, 255, "W_box", size=(200, 100))
    wnd2 += struct.pack(">4f", 4, 4, 6, 6) + bytes([8, 0, 0, 0])
    head_len = 8 + len(wnd2) + 8        # section header + body + the two offsets
    content_off = head_len
    frame_tab_off = head_len + len(content)
    wnd2 += struct.pack(">II", content_off, frame_tab_off)
    wnd2 += content
    frames = b""
    ftab = b""
    fbase = frame_tab_off + 8 * 4
    for i in range(8):
        ftab += struct.pack(">I", fbase + len(frames))
        frames += struct.pack(">HBx", 0, i % 6)
    secs.append(section(b"wnd1", wnd2 + ftab + frames))
    secs.append(section(b"pae1", b""))
    return file_(b"RLYT", secs)


def make_brlan():
    def tag(kind, targets):
        # targets: list of (index, target, curve, keys)
        head = kind + bytes([len(targets), 0, 0, 0])
        offs = 8 + 4 * len(targets)
        body = b""
        tab = b""
        for idx, tgt, curve, keys in targets:
            tab += struct.pack(">I", offs + len(body))
            if curve == 2:
                kd = b"".join(struct.pack(">3f", *k) for k in keys)
            else:
                kd = b"".join(struct.pack(">fHH", k[0], int(k[1]), 0) for k in keys)
            body += bytes([idx, tgt, curve, 0]) + struct.pack(">HHI", len(keys), 0, 12) + kd
        return head + tab + body

    def entry(name, is_mat, tags):
        head = nm(name, 20) + bytes([len(tags), 1 if is_mat else 0, 0, 0])
        offs = 24 + 4 * len(tags)
        tab = b""
        body = b""
        for t in tags:
            tab += struct.pack(">I", offs + len(body))
            body += pad4(t)
        return head + tab + body

    entries = [
        entry("P_pic", False, [
            tag(b"RLPA", [(0, 0, 2, [(0, 10, 0), (10, 110, 0)]),       # x 10 -> 110
                          (0, 5, 2, [(0, 0, 0), (10, 90, 0)])]),       # rotZ 0 -> 90
            tag(b"RLVC", [(0, 16, 2, [(0, 255, 0), (10, 0, 0)])]),     # alpha fade out
            tag(b"RLVI", [(0, 0, 1, [(0, 1), (5, 0)])]),               # hidden from frame 5
        ]),
        entry("mat_pic", True, [
            tag(b"RLMC", [(0, 8, 2, [(0, 255, 0), (10, 100, 0)])]),    # white R fades
            tag(b"RLTS", [(0, 0, 2, [(0, 0, 0), (10, 1, 0)])]),        # tex scroll S
            tag(b"RLTP", [(0, 0, 1, [(0, 0), (4, 1)])]),               # pattern a -> b
        ]),
    ]
    body = struct.pack(">HBBHH", 10, 1, 0, 2, len(entries))   # frames, loop, pad, files, entries
    files = ["a.tpl", "b.tpl"]
    # header is 0x14 bytes from the section start: after dur/loop/files/entries comes
    # the u32 entry-table offset, then the file-name table at 0x14
    ftab = b""
    pool = b""
    for f in files:
        ftab += struct.pack(">I", len(files) * 4 + len(pool))
        pool += f.encode() + b"\0"
    pool = pad4(pool)
    etab_off = 0x14 + len(ftab) + len(pool)
    etab = b""
    ebody = b""
    base = etab_off + 4 * len(entries)
    for e in entries:
        etab += struct.pack(">I", base + len(ebody))
        ebody += pad4(e)
    pai = body + struct.pack(">I", etab_off) + ftab + pool + etab + ebody
    return file_(b"RLAN", [section(b"pai1", pai)])


def make_brfnt():
    # 3 glyph sheet cells: 'A'(idx0) 'B'(1) '1'(2); 8x8 cells in a 32x16 I4 sheet
    cw = ch = 8
    cols, rows, sw, sh = 3, 1, 32, 16
    sheet = bytes(sw * sh // 2)
    # FINF body: type, leading, alter(u16), defaults(3), enc, tglp, cwdh, cmap, h, w, ascent, pad
    finf = bytes([1, 9]) + struct.pack(">H", 2) + bytes([0, 8, 8, 0]) + struct.pack(">III", 0, 0, 0) + bytes([8, 8, 7, 0])
    tglp = bytes([cw, ch, 7, 8]) + struct.pack(">IHHHHHHI", len(sheet), 1, 0, cols, rows, sw, sh, 0)
    cwdh = struct.pack(">HHI", 0, 2, 0) + bytes([0, 6, 7, 1, 7, 8, 0, 4, 5])
    cmap = struct.pack(">HHHHI", ord("A"), ord("B"), 0, 0, 0) + struct.pack(">H", 0)
    cmap2 = struct.pack(">HHHHI", ord("1"), ord("1"), 2, 0, 0) + struct.pack(">H", 1) + struct.pack(">HH", ord("1"), 2)
    secs = [section(b"FINF", finf), section(b"TGLP", tglp), section(b"CWDH", cwdh),
            section(b"CMAP", cmap), section(b"CMAP", cmap2)]
    out = file_(b"RFNT", secs, ver=0x0104)
    # patch the TGLP sheet data offset to the end of the file, then append the sheet
    pos = out.index(b"TGLP") + 8 + 20
    out = bytearray(out)
    struct.pack_into(">I", out, pos, len(out))
    struct.pack_into(">I", out, 8, len(out) + len(sheet))
    return bytes(out) + sheet


if __name__ == "__main__":
    d = sys.argv[1]
    os.makedirs(d, exist_ok=True)
    open(os.path.join(d, "t.brlyt"), "wb").write(make_brlyt())
    open(os.path.join(d, "t.brlan"), "wb").write(make_brlan())
    open(os.path.join(d, "t.brfnt"), "wb").write(make_brfnt())
