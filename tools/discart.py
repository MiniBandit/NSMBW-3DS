#!/usr/bin/env python3
"""HOME Menu icon, banner picture and start-up picture, converted from the title logo
in the disc's own channel banner (files/opening.bnr). The results go to the build
folder, which git ignores: they are the game's art and must never be committed.

Usage: discart.py opening.bnr outdir      -> icon.png, banner.png, banner.wav, splash.bin"""
import os
import struct
import sys
import tempfile
import wave

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import u8  # noqa: E402

SKY = ((58, 150, 235), (176, 226, 255))


def lz77(b):
    if b[:4] == b"LZ77":
        b = b[4:]
    if b[0] != 0x10:
        return b
    size, out, p = int.from_bytes(b[1:4], "little"), bytearray(), 4
    while len(out) < size:
        flags = b[p]
        p += 1
        for k in range(8):
            if len(out) >= size:
                break
            if flags & (0x80 >> k):
                v = b[p] << 8 | b[p + 1]
                p += 2
                for _ in range((v >> 12) + 3):
                    out.append(out[-(v & 0xFFF) - 1])
            else:
                out.append(b[p])
                p += 1
    return bytes(out)


def archive(blob):
    with tempfile.NamedTemporaryFile(suffix=".arc", delete=False) as f:
        f.write(blob)
    try:
        arc, data = u8.read_archive(f.name)
        return {n.split("/")[-1]: data[o:o + s] for n, o, s in arc.files()}
    finally:
        os.unlink(f.name)


def rgb5a3(tpl):
    """First picture of a TPL, which must be RGB5A3 (the logos are)."""
    img = struct.unpack(">I", tpl[12:16])[0]
    h, w, fmt, off = struct.unpack(">HHII", tpl[img:img + 12])
    if fmt != 5:
        raise ValueError(f"picture format {fmt}, expected 5")
    im = Image.new("RGBA", (w, h))
    px, q = im.load(), off
    for y in range(0, h, 4):
        for x in range(0, w, 4):
            for j in range(4):
                for i in range(4):
                    v = tpl[q] << 8 | tpl[q + 1]
                    q += 2
                    if x + i >= w or y + j >= h:
                        continue
                    if v >> 15:
                        c = tuple((v >> s & 31) * 255 // 31 for s in (10, 5, 0)) + (255,)
                    else:
                        c = tuple((v >> s & 15) * 17 for s in (8, 4, 0)) + ((v >> 12 & 7) * 255 // 7,)
                    px[x + i, y + j] = c
    return im


def sky(w, h):
    im = Image.new("RGBA", (w, h))
    for y in range(h):
        t = y / max(1, h - 1)
        im.paste(tuple(round(a + (b - a) * t) for a, b in zip(*SKY)) + (255,), (0, y, w, y + 1))
    return im


def fit(logo, w, h):
    s = min(w / logo.width, h / logo.height)
    return logo.resize((round(logo.width * s), round(logo.height * s)), Image.LANCZOS)


def centred(back, logo):
    back.alpha_composite(logo, ((back.width - logo.width) // 2, (back.height - logo.height) // 2))
    return back


def main():
    src, out = sys.argv[1:3]
    d = open(src, "rb").read()
    top = archive(d[d.index(b"\x55\xaa\x38\x2d"):])
    inner = archive(lz77(top["banner.bin"][32:]))       # after the IMD5 header
    name = next(n for n in inner if n.startswith("wiiMario_Title_logo"))
    logo = rgb5a3(inner[name])
    logo = logo.crop(logo.getbbox())
    os.makedirs(out, exist_ok=True)
    centred(sky(48, 48), fit(logo, 46, 46)).convert("RGB").save(os.path.join(out, "icon.png"))
    centred(Image.new("RGBA", (256, 128)), fit(logo, 240, 116)).save(os.path.join(out, "banner.png"))
    splash = centred(Image.new("RGBA", (400, 240), (0, 0, 0, 255)), fit(logo, 330, 180)).convert("RGB")
    # the screen's own order: columns from the left, each from the bottom up, BGR
    r, g, b = splash.split()
    turned = Image.merge("RGB", (b, g, r)).transpose(Image.ROTATE_270)
    with open(os.path.join(out, "splash.bin"), "wb") as f:
        f.write(turned.tobytes())
    with wave.open(os.path.join(out, "banner.wav"), "wb") as f:      # silent
        f.setnchannels(2)
        f.setsampwidth(2)
        f.setframerate(22050)
        f.writeframes(bytes(22050 * 4 // 2))


if __name__ == "__main__":
    main()
