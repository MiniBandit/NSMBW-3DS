#!/usr/bin/env python3
"""
mksfx.py - the game's own sound effects for the 3DS.

The list of effects is SFX_LIST in source/audio.h. Each is a sequence in the
disc's sound archive; tools/rseq.py plays it on the archive's instruments, as
the Wii does, and the result is stored at the volume the archive gives it.
Nothing is made up here: a sound that cannot be played is reported and left out.

Writes romfs/sfx/<sound>.pcm: "PCM1", f32 rate, u32 samples, s16 LE mono.

Usage:
    python3 tools/mksfx.py [--outdir build/romfs/sfx]
    python3 tools/mksfx.py --find JUMP              # what the archive holds
    python3 tools/mksfx.py --wav DIR SE_PLY_JUMP    # listen to some on the computer
"""
import argparse
import os
import re
import struct
import sys
import wave
from concurrent.futures import ProcessPoolExecutor

import brsar
import brstm
import rseq
from host import workers
from u8 import read_archive

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BRSAR = "extracted/files/Sound/wii_mj2d_sound.brsar"
QUIET = 60          # a tail below this level (of 32767) is cut off
_arc = None


def wanted():
    with open(os.path.join(ROOT, "source", "audio.h")) as f:
        return re.findall(r'X\(\w+,\s*"(\w+)"\)', f.read())


ROOF = ["SE_VOC_PCH_HELP", "SE_VOC_JR_PROV1", "SE_VOC_JR_PROV2", "SE_VOC_JR_JUMP", "SE_VOC_JR_GO", "SE_VOC_JR_ANGRY",
        "SE_VOC_JR_SURPRISE", "SE_BOSS_JR_JUMP_S", "SE_BOSS_JR_JUMP_L", "SE_BOSS_JR_LAND", "SE_BOSS_SHIP_PRPL"]


def film_sounds():
    """The story scenes' sounds: [(number, name, seconds there are for it)]. Some are engines
    that run until the view changes, so a sound ends with the cut it starts in."""
    b = brsar.Brsar(BRSAR)
    names = [n for n in b.sounds if n.startswith("SE_DEMO_")]
    out = []
    for film in ("", "_ed", "_omake"):
        cues = _cues("moviedata", f"demodata{film}.bin")
        ends = sorted(f for f, kind, *_ in cues if kind in (1, 5))
        for f, kind, n, *_ in _cues("moviesound", f"demosound{film or '_op'}.bin"):
            if kind == 3 and n < len(names):
                out.append((n, names[n], min([e for e in ends if e > f], default=f + 240) / 60 - f / 60))
    # and those of the scene on a castle's roof (source/rooftop.c)
    names = list(b.sounds)
    out += [(names.index(n), n, 6) for n in ROOF]
    return out


def _cues(arc, name):
    a, blob = read_archive(f"extracted/files/MovieDemo/{arc}.arc")
    f = next((blob[o:o + size] for n, o, size in a.files() if n == name), b"")
    return [r for r in struct.iter_unpack(">9i", f[:len(f) // 36 * 36]) if 1 <= r[1] <= 6]


def convert(name, seconds=rseq.MAX_SECONDS):
    """-> (rate, pcm, notes, commands not played)"""
    global _arc
    b = _arc = _arc or brsar.Brsar(BRSAR)
    w = b.wave_of(name) if name in b.sounds else None
    if w:                              # a recording by itself, no notes to play
        pcm = brstm.decode_dsp(w["data"], w["coefs"], w["nsamples"])
        v = b.volume.get(name, 127) / 127.0
        return w["rate"], [max(-32768, min(32767, int(s * v))) for s in pcm], 1, []
    if name not in b.seq_bank:
        raise ValueError("not a sequence in the archive")
    bank, d, base, start = brsar.seq_info(b, name)
    cache, regions = {}, {}

    def region(prg, key):
        k = (prg, key)
        if k not in regions:
            regions[k] = brsar.bank_region(b, bank, prg, key)
        return regions[k]

    def decode(w):
        k = id(w)
        if k not in cache:
            if w.get("pcm16"):
                cache[k] = list(struct.unpack(">%dh" % (len(w["data"]) // 2), w["data"]))
            else:
                cache[k] = brstm.decode_dsp(w["data"], w["coefs"], w["nsamples"])
        return cache[k]

    p = rseq.Player(d, base, start, region, decode)
    out = p.play(seconds)
    n = len(out)
    while n and abs(out[n - 1]) < QUIET:
        n -= 1
    pcm = rseq.to_pcm(out[:n], b.volume[name] / 127.0, fade=rseq.RATE // 100)
    if not pcm:
        raise ValueError("made no sound")
    return rseq.RATE, pcm, len(p.notes), sorted(p.odd)


def work(name, seconds=rseq.MAX_SECONDS):
    try:
        return name, convert(name, seconds), None
    except Exception as e:
        return name, None, f"{type(e).__name__}: {e}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--outdir", default=None)
    ap.add_argument("--find", default=None, help="list the archive's sounds with this in their name")
    ap.add_argument("--wav", default=None, metavar="DIR", help="write WAV files there instead")
    ap.add_argument("--film", default=None, metavar="DIR", help="write the story scenes' sounds there, by number")
    ap.add_argument("names", nargs="*")
    args = ap.parse_args()
    os.chdir(ROOT)
    if args.find:
        b = brsar.Brsar(BRSAR)
        print("\n".join(n for n in sorted(b.sounds) if args.find in n))
        return 0
    if args.film:
        os.makedirs(args.film, exist_ok=True)
        todo = film_sounds()
        with ProcessPoolExecutor(workers(200)) as ex:
            for (n, name, _), (_, r, err) in zip(todo, ex.map(work, [t[1] for t in todo], [t[2] for t in todo])):
                if err:
                    print(f"film {name}: left out: {err}")
                else:
                    with open(os.path.join(args.film, f"{n}.pcm"), "wb") as f:
                        f.write(b"PCM1" + struct.pack(f"<fI{len(r[1])}h", r[0], len(r[1]), *r[1]))
        print(f"{len(todo)} sounds of the story scenes")
        return 0
    outdir = args.wav or args.outdir or os.path.join(ROOT, "build", "romfs", "sfx")
    os.makedirs(outdir, exist_ok=True)
    names = args.names or wanted()
    if not args.wav:
        for f in os.listdir(outdir):          # effects no longer in the list
            if f.endswith(".pcm") and f[:-4] not in names:
                os.remove(os.path.join(outdir, f))
    bad = 0
    with ProcessPoolExecutor(workers(200)) as ex:
        for name, r, err in ex.map(work, names):
            if err:
                bad += 1
                print(f"sfx {name}: left out: {err}")
                continue
            rate, pcm, notes, odd = r
            data = struct.pack(f"<{len(pcm)}h", *pcm)
            if args.wav:
                with wave.open(os.path.join(outdir, name + ".wav"), "wb") as w:
                    w.setparams((1, 2, rate, 0, "NONE", ""))
                    w.writeframes(data)
            else:
                with open(os.path.join(outdir, name + ".pcm"), "wb") as f:
                    f.write(b"PCM1" + struct.pack("<fI", rate, len(pcm)) + data)
            note = f"  (not played: {', '.join(hex(o) for o in odd)})" if odd else ""
            print(f"sfx {name}: {notes} notes, {len(pcm) / rate:.2f}s{note}")
    print(f"{len(names) - bad} of {len(names)} effects")
    return 0


if __name__ == "__main__":
    sys.exit(main())
