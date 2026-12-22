#!/usr/bin/env python3
"""tools/rseq.py against hand-written sequences and a synthetic instrument."""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import rseq  # noqa: E402

SR = rseq.RATE
sine = [int(10000 * math.sin(2 * math.pi * 440 * i / SR)) for i in range(SR)]


def var(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(out))


def s16(n):
    return struct.pack(">h", n)


def u24(n):
    return n.to_bytes(3, "big")


def instrument(loop=1, **kw):
    r = dict(wave=dict(rate=SR, loop=loop, loop_start=0), orig_key=60, attack=127, decay=127,
             sustain=127, release=127, volume=127, pitch=1.0)
    r.update(kw)
    return r


def play(seq, r=None, seconds=2.0, **kw):
    r = r or instrument()
    p = rseq.Player(bytes(seq), 0, 0, lambda prg, key: r, lambda w: sine, **kw)
    return p, p.play(seconds)


def crossings(x):
    return sum(1 for a, b in zip(x, x[1:]) if (a < 0) != (b < 0))


END = bytes([0xFF])
note = lambda key, n, vel=127: bytes([key, vel]) + var(n)   # noqa: E731

# --- tempo, program, a wait between two notes: 120 bpm, 48 ticks = 0.5 s
p, _ = play(bytes([0xE1]) + s16(120) + bytes([0x81]) + var(3) + note(60, 48) + bytes([0x80]) + var(24)
            + note(64, 48, 90) + END)
assert [(k, v, n, g) for _, _, k, v, n, g in p.notes] == [(60, 127, 48, 3), (64, 90, 48, 3)]
assert abs(p.notes[1][0] - 750) <= 2, p.notes

# --- the Wii's 0xB0 is the timebase (one byte), not the DS's "set variable"
p, _ = play(bytes([0xB0, 96]) + note(60, 96) + note(62, 10) + END)
assert abs(p.notes[1][0] - 500) <= 2, p.notes

# --- loop, transpose, call and return
sub = 40
s = bytes([0xC3, 0xFE, 0xD4, 3]) + note(48, 6) + bytes([0xFC, 0x8A]) + u24(sub) + note(50, 6) + END
s += bytes(sub - len(s)) + note(72, 6) + bytes([0xFD])
p, _ = play(s)
assert [n[2] for n in p.notes] == [46, 46, 46, 70, 48], p.notes

# --- a second track runs at the same time
s = bytes([0x88, 1]) + u24(sub) + note(60, 48) + END
s += bytes(sub - len(s)) + note(72, 24) + END
p, _ = play(s)
assert sorted((n[1], n[2]) for n in p.notes) == [(0, 60), (1, 72)] and p.notes[1][0] < 12   # one tick later

# --- variables sit behind 0xF0: set, compare, "if"; and a wait taken from one
s = (bytes([0xF0, 0x80, 1]) + s16(24) + bytes([0xF0, 0x90, 1]) + s16(24) + bytes([0xA2]) + note(61, 4)
     + bytes([0xF0, 0x95, 1]) + s16(24) + bytes([0xA2]) + note(62, 4) + bytes([0xA1, 0x80, 1]) + note(63, 4) + END)
p, _ = play(s)
assert [n[2] for n in p.notes] == [61, 63], p.notes
assert abs(p.notes[1][0] - 28 * 60000 / 120 / 48) <= 2

# --- endless loops stop at the time limit; loops without a wait do not hang
p, out = play(note(60, 24) + bytes([0x89]) + u24(0), seconds=1.0)
assert len(out) == SR and len(p.notes) >= 3
play(bytes([0x89]) + u24(0))

# --- an octave up is twice the frequency; the note ends when it should
_, a = play(note(60, 48) + END)
_, b = play(note(72, 48) + END)
assert 0.45 < len(a) / SR < 0.56, len(a) / SR
assert 1.9 < crossings(b) / crossings(a) < 2.1
# --- half velocity is a quarter of the level (it counts squared)
_, c = play(bytes([60, 64]) + var(48) + END)
assert abs(max(c) / max(a) - (64 / 127) ** 2) < 0.02

# --- a sweep starts off pitch and lands on the note
_, w = play(bytes([0xE3]) + s16(12 * 64) + note(60, 48) + END)
q = SR // 10
assert crossings(w[:q]) > crossings(a[:q]) * 1.6 and crossings(w[4 * q:5 * q - 800]) < crossings(a[:q]) * 1.25

# --- a slow release rings on after the note, falling
_, r = play(note(60, 12) + END, instrument(release=60))
assert len(r) > 1.5 * 0.125 * SR
seg = lambda x, t: max(abs(v) for v in x[int(t * SR):int(t * SR) + 640])   # noqa: E731
assert seg(r, 0.1) > seg(r, 0.4) > seg(r, 0.8)

# --- one-shot instruments that ignore the note's end play to theirs
_, o = play(note(60, 4) + END, instrument(loop=0, no_noteoff=True))
assert abs(len(o) / SR - 1.0) < 0.01

# --- unknown commands are reported, not guessed
p, _ = play(note(60, 4) + bytes([0xF5]) + note(62, 4))
assert len(p.notes) == 1 and 0xF5 in p.odd

assert rseq.to_pcm([100000.0, -50000.0, 20.0, 1.0]) == [32767, -16383]   # loud ones are scaled, silence cut
print("rseq: ok")
