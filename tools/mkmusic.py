#!/usr/bin/env python3
"""
mkmusic.py - pull a course's background music out of its BRSTM for the 3DS.

The Wii's DSP-ADPCM is the same codec the 3DS DSP plays natively, so the
first two channels (the main stereo track) are de-interleaved and kept as
ADPCM, with the decoder coefficients and the decoder state at the loop point,
so the 3DS can play the intro once and then loop seamlessly.

Writes under --outdir (default build/gen, gitignored - derived from the game):
    music_l.bin, music_r.bin   raw DSP-ADPCM, one channel each
    music_meta.h               rate, sample counts, loop point, coefs, contexts
    music.S                    .incbin wrappers

Usage:
    python3 tools/mkmusic.py [--stream STRM_BGM_CHIJOU] [--outdir DIR]
"""

import argparse
import os
import struct
import sys

import brsar
import brstm

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STREAM_DIR = "extracted/files/Sound/stream"
BRSAR = "extracted/files/Sound/wii_mj2d_sound.brsar"


def raw_channels(path):
    """Return (info, coefs per channel, raw ADPCM bytes per channel)."""
    d = open(path, "rb").read()
    head_off = struct.unpack_from(">I", d, 0x10)[0]
    data_off = struct.unpack_from(">I", d, 0x20)[0]
    base = head_off + 8
    p1, = struct.unpack_from(">I", d, head_off + 0x0C)
    p3, = struct.unpack_from(">I", d, head_off + 0x1C)
    s = base + p1
    codec, loop_flag, nch = d[s], d[s + 1], d[s + 2]
    rate, = struct.unpack_from(">H", d, s + 4)
    (loop_start, nsamples, _, nblocks, block_size, _, last_size, _,
     last_padded) = struct.unpack_from(">9I", d, s + 8)
    if codec != 2:
        raise ValueError("expected DSP-ADPCM")
    c = base + p3
    coefs = []
    for ch in range(d[c]):
        eoff, = struct.unpack_from(">I", d, c + 4 + ch * 8 + 4)
        aoff, = struct.unpack_from(">I", d, base + eoff + 4)
        coefs.append(list(struct.unpack_from(">16h", d, base + aoff)))
    streams = [bytearray() for _ in range(nch)]
    pos = data_off + 0x20
    for b in range(nblocks):
        last = b == nblocks - 1
        size = last_size if last else block_size
        step = last_padded if last else block_size
        for ch in range(nch):
            streams[ch] += d[pos:pos + size]
            pos += step
    info = dict(rate=rate, loop=bool(loop_flag), loop_start=loop_start,
                samples=nsamples, channels=nch)
    return info, coefs, streams


# zone music id (course script block 9, byte 22) -> stream on the disc.
# Worked out from which courses use each id; sequenced tracks (Toad houses
# and a few jingles) are not streams and stay silent.
MUSIC_IDS = {
    1: "STRM_BGM_CHIJOU",            # overworld
    2: "STRM_BGM_CHIKA",             # underground
    3: "BGM_SUICHU.32",              # underwater
    4: "athletic_lr.n.32",           # athletic / sky
    5: "BGM_OBAKE.32",               # ghost house
    6: "STRM_BGM_SABAKU",            # desert
    7: "STRM_BGM_YUKI",              # snow
    8: "kazan_lr.n.32",              # volcano
    9: "toride_lr.n.32",             # tower
    10: "BGM_SIRO.32",               # castle
    11: "BGM_HIKOUSEN.32",           # airship
    12: "STRM_BGM_BONUS",            # bonus room
    13: "BGM_LAST_CASTLE_ROUKA_lr.ry.32",
    14: "BGM_TORIDE_BOSS.32",
    15: "shiro_boss_lr.n.32",
    17: "BGM_HIKOUSEN_BOSS.32",
    18: "mori_lr.ry.32",             # forest
    19: "STRM_BGM_MINIGAME",
    20: "STRM_BGM_SANBASHI",         # beach / pier
    21: "kazan_tika_lr.ry.32",       # volcano underground
    22: "peach_castle_lr.n.32",
    23: "staffcredit_lr.ry.32",
    # jingles the game plays itself (not zone music)
    88: "STRM_BGM_MINIGAME_FANFARE_GOOD",
    89: "STRM_BGM_MINIGAME_FANFARE_BAD",
    90: "down_lr.n.32",              # lost a life
    91: "couse_clear_lr.n.32",       # course clear
    92: "BGM_TORIDE_CLEAR.32",       # tower boss beaten
    93: "BGM_SIRO_CLEAR.32",         # castle boss beaten
    94: "title_lr.ry.32",
    95: "STRM_BGM_MENU",             # file select
    # the story scenes
    96: "DEMO_op_lr.ry.32",
    97: "DEMO_end_lr.ry.32",
    # the world maps, 100 + world
    101: "select_map01_nohara_lr.n.32",
    102: "select_map02_sabaku.ry.32",
    103: "select_map03_yuki.ry.32",
    104: "select_map04_umii.ry.32",
    105: "BGM_MAP_W5.32",
    106: "select_map06_cliff_lr.n.32",
    107: "BGM_MAP_W7.32",
    108: "BGM_MAP_W8.32",
    109: "select_map09_rainbow_lr.n.32",
}


def loudness():
    """{stream: how loud the game plays it, 0 to 1}, from its sound archive"""
    b = brsar.Brsar(BRSAR)
    out = {}
    for sound, stream in b.streams.items():       # a sound that is silent on purpose uses one too
        out[stream] = max(out.get(stream, 0), b.volume[sound] / 127.0)
    return out


def pack_stream(name, out_path, volume=1.0):
    """One stream -> a .mus file the game loads from romfs (see audio.c)."""
    info, coefs, streams = raw_channels(os.path.join(STREAM_DIR, name + ".brstm"))
    ls = info["loop_start"] if info["loop"] else 0
    ls -= ls % 14
    chans = [0, 1] if info["channels"] >= 2 else [0, 0]
    nbytes = min(len(streams[c]) for c in chans)
    head = struct.pack("<4sIIIIIIf", b"MUS2", info["rate"], info["samples"], ls,
                       ls // 14 * 8, nbytes, bool(info["loop"]), volume)
    for c in chans:
        data = bytes(streams[c][:nbytes])
        pcm = brstm.decode_dsp(data, coefs[c], ls) if ls else []
        h1 = pcm[-1] if len(pcm) >= 1 else 0
        h2 = pcm[-2] if len(pcm) >= 2 else 0
        head += struct.pack("<16hHHhh", *coefs[c], data[0], data[ls // 14 * 8], h1, h2)
    with open(out_path, "wb") as f:
        f.write(head)
        for c in chans:
            f.write(bytes(streams[c][:nbytes]))
    return info


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stream", default="STRM_BGM_CHIJOU")
    ap.add_argument("--outdir", default=None)
    ap.add_argument("--romfs", default=None,
                    help="write every course track to DIR/<id>.mus instead")
    args = ap.parse_args()
    os.chdir(ROOT)
    if args.romfs:
        os.makedirs(args.romfs, exist_ok=True)
        loud = loudness()
        for mid, name in sorted(MUSIC_IDS.items()):
            out = os.path.join(args.romfs, f"{mid}.mus")
            try:
                info = pack_stream(name, out, loud.get(name, 1.0))
                print(f"music {mid}: {name} {info['samples'] / info['rate']:.0f}s")
            except Exception as e:
                print(f"music {mid}: {name}: {e}")
        return 0
    outdir = args.outdir or os.path.join(ROOT, "build", "gen")
    os.makedirs(outdir, exist_ok=True)

    info, coefs, streams = raw_channels(
        os.path.join(STREAM_DIR, args.stream + ".brstm"))
    ls = info["loop_start"] if info["loop"] else 0
    if ls % 14:
        ls -= ls % 14              # loop on a frame boundary
    lines = ["// generated by tools/mkmusic.py - do not edit", "#pragma once",
             f"#define MUSIC_RATE {info['rate']}",
             f"#define MUSIC_SAMPLES {info['samples']}",
             f"#define MUSIC_LOOP_START {ls}",
             f"#define MUSIC_LOOP_BYTE {ls // 14 * 8}"]
    names = []
    for ch, side in ((0, "l"), (1, "r")):
        data = bytes(streams[ch])
        # decoder state at the loop point
        pcm = brstm.decode_dsp(data, coefs[ch], ls) if ls else []
        h1 = pcm[-1] if len(pcm) >= 1 else 0
        h2 = pcm[-2] if len(pcm) >= 2 else 0
        loop_ps = data[ls // 14 * 8]
        fname = f"music_{side}.bin"
        with open(os.path.join(outdir, fname), "wb") as f:
            f.write(data)
        names.append(fname)
        lines.append(f"#define MUSIC_{side.upper()}_BYTES {len(data)}")
        lines.append(f"static const short music_coefs_{side}[16] = "
                     "{" + ", ".join(str(v) for v in coefs[ch]) + "};")
        lines.append(f"#define MUSIC_{side.upper()}_START_PS {data[0]}")
        lines.append(f"#define MUSIC_{side.upper()}_LOOP_PS {loop_ps}")
        lines.append(f"#define MUSIC_{side.upper()}_LOOP_H1 {h1}")
        lines.append(f"#define MUSIC_{side.upper()}_LOOP_H2 {h2}")
    with open(os.path.join(outdir, "music_meta.h"), "w") as f:
        f.write("\n".join(lines) + "\n")
    inc = lambda n: os.path.relpath(os.path.join(outdir, n), ROOT).replace(os.sep, "/")
    with open(os.path.join(outdir, "music.S"), "w") as f:
        f.write("// generated by tools/mkmusic.py - do not edit\n"
                "\t.section .rodata\n"
                "\t.align\t4\n\t.globl\tmusic_l\n"
                f"music_l:\n\t.incbin \"{inc('music_l.bin')}\"\n"
                "\t.align\t4\n\t.globl\tmusic_r\n"
                f"music_r:\n\t.incbin \"{inc('music_r.bin')}\"\n")
    print(f"music {args.stream}: {info['rate']} Hz, {info['samples']} samples "
          f"({info['samples'] / info['rate']:.1f}s), loop at {ls}, "
          f"{len(streams[0])} bytes per channel")
    return 0


if __name__ == "__main__":
    sys.exit(main())
