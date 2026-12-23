#!/usr/bin/env python3
"""The credits: their text and the bricks with letters on that it is made of.

    mkstaff.py <staffroll.bin> <Object folder> <output .bin> <sheet .png>
"""
import struct
import sys

import numpy as np
from PIL import Image

from brres import Brres, decode_tex0, u32

CELL, ACROSS, SIDE = 32, 16, 512
FONT = "staffRollFont%03d"
BRICKS = ["block_anime.0", "block_anime.1", "block_anime.2", "block_anime.3"]
WHITE, YELLOW = (255, 255, 255), (255, 255, 114)      # names, headings
SPACE = 255


def archive(path):
    with open(path, "rb") as f:
        b = f.read()
    o = b.find(b"bres")
    return Brres(b[o:o + u32(b, o + 8)])


def lines_of(d):
    """[(column, [code])]; the text comes as one word a letter."""
    w = struct.unpack(">%dI" % (len(d) // 4), d)
    out, i = [], 1
    for _ in range(w[0]):
        if w[i] == 0xFFFFFFFF:
            out.append((0, []))
            i += 1
        else:
            out.append((w[i], list(w[i + 2:i + 2 + w[i + 1]])))
            i += 2 + w[i + 1]
    return out


def main():
    text, objects, out, png = sys.argv[1:5]
    with open(text, "rb") as f:
        lines = lines_of(f.read())
    br = archive(objects + "/staffRollBlock.arc")
    pic = lambda b, n: decode_tex0(b.d, b.groups["Textures(NW4R)"][n], None)[2].astype(float)
    fonts = {}
    dark, light = np.array((39, 50, 54.0)), np.array((175, 164, 141.0))
    cells = []
    for n in BRICKS:                                      # their colour is worked out by the material
        t = pic(br, n)
        cells.append(np.dstack([dark + (light - dark) * t[..., :3] / 255, t[..., 3]]))
    cells.append(pic(archive(objects + "/block_broken.arc"), "broken"))
    index, body = {}, struct.pack("<H", len(lines))
    for column, codes in lines:
        got = []
        for c in codes:
            if not c & 0xFFF0:
                got += [SPACE, 0]
                continue
            char, heading = (c & 0xFFFF) >> 4, c >> 28 == 1
            if (char, heading) not in index:
                row = char // 16
                if row not in fonts:
                    fonts[row] = pic(br, FONT % row)
                im = fonts[row][:, char % 16 * 32:char % 16 * 32 + 32].copy()
                im[..., :3] *= np.array(YELLOW if heading else WHITE) / 255
                index[char, heading] = len(cells)
                cells.append(im)
            got += [index[char, heading], c & 15]
        body += struct.pack("<BB", column, len(codes)) + bytes(got)
    if len(cells) >= SPACE:
        sys.exit("error: the credits use too many different letters")
    sheet = np.zeros((SIDE, SIDE, 4), np.uint8)
    for i, c in enumerate(cells):
        sheet[i // ACROSS * CELL:i // ACROSS * CELL + CELL, i % ACROSS * CELL:i % ACROSS * CELL + CELL] = np.clip(c, 0, 255)
    Image.fromarray(sheet).save(png)
    with open(out, "wb") as f:
        f.write(body)


if __name__ == "__main__":
    main()
