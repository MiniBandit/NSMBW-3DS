#!/usr/bin/env python3
"""tools/rseq.py against hand-written sequences and a synthetic instrument."""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import rseq  # noqa: E402


def var(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(out))


def u24(n):
    return n.to_bytes(3, "big")


# --- a single track: tempo, program, two notes with a wait between
seq = (bytes([0xE1]) + struct.pack(">h", 120) + bytes([0x81]) + var(3)
       + bytes([60, 100]) + var(48) + bytes([0x80]) + var(24) + bytes([64, 90]) + var(96)
       + bytes([0xFF]))
notes, tempos = rseq.parse(seq, 0, 0)
assert [(n.tick, n.length, n.key, n.vel, n.prg) for n in notes] == [(0, 48, 60, 100, 3), (72, 96, 64, 90, 3)], notes
assert abs(rseq.tick_seconds(tempos, 48) - 0.5) < 1e-9          # 120 bpm: 48 ticks = 0.5 s
assert abs(rseq.tick_seconds([(0, 120), (48, 60)], 96) - 1.5) < 1e-9   # slower after one beat

# --- a loop of 3 notes, transpose, bend and sweep carried onto the note
seq = (bytes([0xC3, 0xFE])                                       # transpose -2
       + bytes([0xC4, 64, 0xC5, 12])                              # bend +64, range 12
       + bytes([0xE3]) + struct.pack(">h", 128)                   # sweep
       + bytes([0xD4, 3]) + bytes([48, 127]) + var(12) + bytes([0xFC]) + bytes([0xFF]))
notes, _ = rseq.parse(seq, 0, 0)
assert len(notes) == 3 and [n.tick for n in notes] == [0, 12, 24]
assert notes[0].key == 46 and notes[0].bend == 64 and notes[0].bend_range == 12 and notes[0].sweep == 128

# --- open_track with a call: the second track plays concurrently
sub_off = 40
main = bytes([0x88, 1]) + u24(sub_off) + bytes([60, 100]) + var(48) + bytes([0xFF])
main += bytes(sub_off - len(main))
main += bytes([72, 80]) + var(24) + bytes([0xFF])
notes, _ = rseq.parse(main, 0, 0)
by_track = {n.track: n for n in notes}
assert by_track[0].key == 60 and by_track[1].key == 72 and by_track[1].tick == 0

# --- variables and a prefix: setvar v1=5, then a wait whose time comes from v1
seq = (bytes([0xB0, 1]) + struct.pack(">h", 5) + bytes([0xA1, 1, 0x80])
       + bytes([60, 100]) + var(10) + bytes([0xFF]))
notes, _ = rseq.parse(seq, 0, 0)
assert notes[0].tick == 5

# --- an endless jump is cut off by the time limit, not hung
seq = bytes([60, 100]) + var(24) + bytes([0x89]) + u24(0)
notes, _ = rseq.parse(seq, 0, 0)
assert 2 < len(notes) < rseq.MAX_OPS

# --- unknown commands stop the track, keeping earlier notes
seq = bytes([60, 100]) + var(24) + bytes([0xF5, 62, 100]) + var(24)
notes, _ = rseq.parse(seq, 0, 0)
assert len(notes) == 1

# --- rendering: a 1 s sine at 32 kHz as the instrument; one note an octave up
# plays at twice the frequency, so it crosses zero twice as often
SR = 32000
wave = dict(rate=SR, loop=1, loop_start=0)
pcm = [int(10000 * math.sin(2 * math.pi * 440 * i / SR)) for i in range(SR)]
region = dict(wave=wave, orig_key=60, attack=127, decay=127, sustain=127,
              release=127, volume=127, pan=64, pitch=1.0)


def zero_crossings(x):
    return sum(1 for a, b in zip(x, x[1:]) if (a < 0) != (b < 0))


def play(key):
    seq = bytes([key, 127]) + var(96) + bytes([0xFF])      # 1 s at 120 bpm
    notes, tempos = rseq.parse(seq, 0, 0)
    rate, out = rseq.render(notes, tempos, lambda p, k: region, lambda w: pcm, SR)
    return rate, out


rate, a = play(60)
rate, b = play(72)
ca, cb = zero_crossings(a[:SR // 2]), zero_crossings(b[:SR // 2])
assert 400 < ca < 480, ca                      # ~440 Hz over half a second: 440 crossings
assert abs(cb - 2 * ca) < 0.06 * ca, (ca, cb)  # an octave up: double
assert max(a) > 9000 and len(a) >= SR          # full level, at least the note's length
print("rseq ok")
