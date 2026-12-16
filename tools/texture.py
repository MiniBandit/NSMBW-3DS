#!/usr/bin/env python3
"""Decode NSMBWii GX RGB5A3 textures (Pa*.arc *_tex.bin) to PNG.

The .LZ members decompress to raw GX texel data: 16-bit big-endian RGB5A3
texels. RGB5A3 decoding is verified against Dolphin's
TextureDecoder_Generic.cpp (DecodePixel_RGB5A3):

    bit15 set   -> opaque 5-5-5:  R = bits 14-10, G = bits 9-5, B = bits 4-0, A = 0xFF
    bit15 clear -> 3-bit alpha + 4/4/4:
                   A = bits 14-12, R = bits 11-8, G = bits 7-4, B = bits 3-0

Pixels may be stored linearly or interleaved into 4x4-pixel blocks. This tool
renders the plausible layouts to PNG so the correct one can be identified by
inspection, and prints colour statistics as a text fallback.

Usage:
    python3 texture.py <decompressed_tex.bin> [--outdir DIR]
"""

import argparse
import os
import struct
import sys

try:
    from PIL import Image
except ImportError:  # pragma: no cover
    Image = None


def decode_rgb5a3(data: bytes) -> list:
    """Decode a buffer of BE 16-bit RGB5A3 texels into a list of (r,g,b,a)."""
    n = len(data) // 2
    out = [None] * n
    for i in range(n):
        v = struct.unpack_from(">H", data, i * 2)[0]
        if v & 0x8000:
            r = (v >> 10) & 0x1F
            g = (v >> 5) & 0x1F
            b = v & 0x1F
            r8 = (r << 3) | (r >> 2)
            g8 = (g << 3) | (g >> 2)
            b8 = (b << 3) | (b >> 2)
            out[i] = (r8, g8, b8, 0xFF)
        else:
            a = (v >> 12) & 0x7
            r = (v >> 8) & 0xF
            g = (v >> 4) & 0xF
            b = v & 0xF
            a8 = (a << 5) | (a << 2) | (a >> 1)
            r8 = (r << 4) | r
            g8 = (g << 4) | g
            b8 = (b << 4) | b
            out[i] = (r8, g8, b8, a8)
    return out


def render_linear(pixels, w, h):
    """pixels is a flat row-major list of (r,g,b,a), length w*h."""
    img = Image.new("RGBA", (w, h))
    img.putdata(pixels[: w * h])
    return img


def render_blocked(pixels, w, h, intra="row"):
    """Untile 4x4-pixel blocks. blocks are block-row-major; within a block the
    16 texels are either row-major (intra='row') or column-major (intra='col').
    `pixels` is the raw texel list in file order (block-major)."""
    bw, bh = w // 4, h // 4
    img = Image.new("RGBA", (w, h))
    out = [None] * (w * h)
    for by in range(bh):
        for bx in range(bw):
            b = by * bw + bx
            base = b * 16
            for ty in range(4):
                for tx in range(4):
                    t = (ty * 4 + tx) if intra == "row" else (tx * 4 + ty)
                    x = bx * 4 + tx
                    y = by * 4 + ty
                    out[y * w + x] = pixels[base + t]
    img.putdata(out)
    return img


def stats(img):
    px = list(img.getdata())
    n = len(px)
    transparent = sum(1 for p in px if p[3] == 0)
    opaque = [p for p in px if p[3] > 0]
    green = sum(1 for p in opaque if p[1] > p[0] and p[1] > p[2])
    brown = sum(1 for p in opaque if p[0] >= p[1] and p[0] > p[2] and p[1] > p[2])
    return {
        "total": n,
        "transparent": transparent,
        "opaque": len(opaque),
        "green_pct": (100.0 * green / len(opaque)) if opaque else 0.0,
        "brown_pct": (100.0 * brown / len(opaque)) if opaque else 0.0,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("--outdir", default=None)
    args = ap.parse_args()

    if Image is None:
        print("ERROR: Pillow not available", file=sys.stderr)
        return 2

    data = open(args.input, "rb").read()
    if len(data) % 2:
        print(f"WARNING: odd length {len(data)}", file=sys.stderr)
    pixels = decode_rgb5a3(data)
    print(f"decoded {len(pixels)} texels from {args.input}")

    outdir = args.outdir or os.path.dirname(os.path.abspath(args.input))
    os.makedirs(outdir, exist_ok=True)
    stem = os.path.splitext(os.path.basename(args.input))[0]

    variants = []
    for (w, h) in ((1024, 256), (512, 512)):
        variants.append((f"{stem}_linear_{w}x{h}", render_linear(pixels, w, h)))
        variants.append((f"{stem}_blocked_{w}x{h}_row", render_blocked(pixels, w, h, "row")))
        variants.append((f"{stem}_blocked_{w}x{h}_col", render_blocked(pixels, w, h, "col")))

    for name, img in variants:
        path = os.path.join(outdir, name + ".png")
        img.save(path)
        s = stats(img)
        print(
            f"{name}: {s['opaque']}/{s['total']} opaque, "
            f"green {s['green_pct']:.1f}%, brown {s['brown_pct']:.1f}%  -> {path}"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())