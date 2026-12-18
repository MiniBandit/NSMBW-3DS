#!/usr/bin/env python3
"""
mksfx.py - pull sound effects out of the game's sound archive for the 3DS.

NSMBW's effects are sequences (RSEQ) played on instrument banks (RBNK). Many
are synthesised from tiny looped waveforms with pitch sweeps, which would
need a full sequencer; the ones listed here play a real recorded sample on
their first note, so that sample is taken (at the note's pitch and volume)
and decoded to 16-bit PCM.

Writes romfs/sfx/<name>.pcm: "PCM1", f32 rate, u32 samples, s16 LE mono.

Usage:
    python3 tools/mksfx.py [--outdir build/romfs/sfx]
"""
import argparse
import os
import struct
import sys

import brsar
import brstm
import rseq

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BRSAR = "extracted/files/Sound/wii_mj2d_sound.brsar"

# file name in romfs (keep in sync with source/audio.h) -> sound in the archive
SFX = [
    ("coin", "SE_OBJ_GET_COIN"),
    ("grow", "SE_PLY_CHANGE_BIG"),
    ("break", "SE_OBJ_BLOCK_BREAK"),
    ("fire", "SE_PLY_THROW_FIRE"),
    ("pipe", "SE_PLY_DOKAN_IN_OUT"),
    ("oneup", "SE_SYS_100COIN_ONE_UP"),
    ("pow", "SE_OBJ_POW_BLOCK_QUAKE"),
    ("pound", "SE_PLY_HIP_ATTACK"),
]

# Effects played by the sequencer (tools/rseq.py): file name -> sound names to
# try, first one the archive has (the archive's names are not documented here;
# `--find JUMP` lists what it holds, `--name jump=SE_...` overrides).
SEQUENCED = [
    ("jump", ["SE_PLY_JUMP", "SE_PLY_JUMP_S", "SE_PLY_JUMP_SMALL", "SE_PLY_JUMP_BIG"]),
    ("stomp", ["SE_EMY_FUMU_1", "SE_EMY_FUMU", "SE_PLY_FUMU", "SE_EMY_DOWN"]),
]


def find_sound(b, cands):
    for c in cands:
        if c in b.sounds:
            return c
    for c in cands:   # a prefix match (SE_PLY_JUMP -> SE_PLY_JUMP_xxx), sequences only
        for n in sorted(b.sounds):
            if n.startswith(c) and n in b.seq_bank:
                return n
    return None


def render_sequence(b, name):
    bank, d, base, start = brsar.seq_info(b, name)
    notes, tempos = rseq.parse(d, base, start)
    memo = {}

    def region(prg, key):
        k = (prg, key)
        if k not in memo:
            memo[k] = brsar.bank_region(b, bank, prg, key)
        return memo[k]

    cache = {}

    def decode(w):
        k = (len(w["data"]), w["data"][:16])
        if k not in cache:
            if w.get("pcm16"):
                cache[k] = list(struct.unpack(">%dh" % (len(w["data"]) // 2), w["data"]))
            else:
                cache[k] = brstm.decode_dsp(w["data"], w["coefs"], w["nsamples"])
        return cache[k]

    rate, pcm = rseq.render(notes, tempos, region, decode)
    while pcm and abs(pcm[-1]) < 8:   # trim the silent tail
        pcm.pop()
    return rate, pcm, len(notes)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--outdir", default=None)
    ap.add_argument("--find", default=None, help="list sounds whose name contains this and exit")
    ap.add_argument("--name", action="append", default=[], metavar="FILE=SOUND",
                    help="use this archive sound for a sequenced effect (jump, stomp)")
    args = ap.parse_args()
    os.chdir(ROOT)
    outdir = args.outdir or os.path.join(ROOT, "build", "romfs", "sfx")
    os.makedirs(outdir, exist_ok=True)
    b = brsar.Brsar(BRSAR)
    if args.find:
        for n in sorted(b.sounds):
            if args.find in n:
                print(n, "(sequence)" if n in b.seq_bank else "")
        return 0
    over = dict(a.split("=", 1) for a in args.name)
    for fname, cands in SEQUENCED:
        name = over.get(fname) or find_sound(b, cands)
        if not name or name not in b.seq_bank:
            print(f"sfx {fname}: no sequence found (tried {', '.join(cands)}); "
                  f"see --find and --name {fname}=SOUND")
            continue
        try:
            rate, pcm, nn = render_sequence(b, name)
            if not pcm:
                print(f"sfx {fname}: {name}: sequence made no sound ({nn} notes)")
                continue
            with open(os.path.join(outdir, fname + ".pcm"), "wb") as f:
                f.write(b"PCM1" + struct.pack("<fI", rate, len(pcm)))
                f.write(struct.pack(f"<{len(pcm)}h", *pcm))
            print(f"sfx {fname}: {name} sequenced, {nn} notes, {len(pcm) / rate:.2f}s")
        except Exception as e:
            print(f"sfx {fname}: {name}: {e}")
    for fname, name in SFX:
        try:
            bank, prg, key, vel = brsar.seq_first_note(b, name)
            w, orig = brsar.bank_wave(b, bank, prg, key)
            pcm = brstm.decode_dsp(w["data"], w["coefs"], w["nsamples"])
            rate = w["rate"] * 2 ** ((key - orig) / 12.0)
            gain = vel / 127.0
            pcm = [max(-32768, min(32767, int(v * gain))) for v in pcm]
            while rate > 48000:   # keep the DSP's playback ratio sane
                pcm = [(pcm[i] + pcm[i + 1]) // 2 for i in range(0, len(pcm) - 1, 2)]
                rate /= 2
            with open(os.path.join(outdir, fname + ".pcm"), "wb") as f:
                f.write(b"PCM1" + struct.pack("<fI", rate, len(pcm)))
                f.write(struct.pack(f"<{len(pcm)}h", *pcm))
            print(f"sfx {fname}: {name} {len(pcm) / rate:.2f}s at {rate:.0f} Hz")
        except Exception as e:
            print(f"sfx {fname}: {name}: {e}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
