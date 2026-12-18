#!/usr/bin/env python3
"""
rseq.py - a small sequencer for the game's sound effects (RSEQ on RBNK).

Most of NSMBW's effects (jump, stomp, ...) are not recorded samples but short
sequences: notes on instruments whose waves are tiny looped waveforms, with
pitch sweeps and envelopes. This reads the sequence commands, schedules the
notes of every track, and mixes the instrument waves into one PCM buffer.

Command set follows the NW4R sequence format as far as it is known to this
project: notes, waits, program change, track opening, jump / call / return,
loops, variables, volume, transpose, pitch bend and range, sweep pitch,
tempo and the envelope overrides. Anything else stops that track, keeping the
notes found so far.

The parser takes plain bytes, so it is tested without the game
(tests/rseq_test.py). Rendering needs a `bank` object with
region(prg, key) -> dict (see brsar.bank_region) and a decoder for waves.
"""
import math
import struct

TICKS_PER_BEAT = 48
MAX_OPS = 6000
MAX_SECONDS = 4.0


class Note:
    __slots__ = ("track", "tick", "length", "key", "vel", "prg", "vol", "bend",
                 "bend_range", "sweep", "attack", "decay", "sustain", "release")

    def __repr__(self):
        return f"Note(t{self.track} @{self.tick} len{self.length} key{self.key} vel{self.vel} prg{self.prg})"


def _u24(d, o):
    return int.from_bytes(d[o:o + 3], "big")


def _s16(d, o):
    return struct.unpack_from(">h", d, o)[0]


def _varlen(d, o):
    v = 0
    while True:
        b = d[o]
        o += 1
        v = (v << 7) | (b & 0x7F)
        if not b & 0x80:
            return v, o


class _Track:
    def __init__(self, no, pos):
        self.no, self.pos = no, pos
        self.tick = 0
        self.prg = 0
        self.transpose = 0
        self.vol = 127
        self.expr = 127
        self.bend = 0
        self.bend_range = 2
        self.sweep = 0
        self.notewait = True
        self.tie = False
        self.attack = self.decay = self.sustain = self.release = None
        self.stack = []
        self.loops = []
        self.done = False
        self.flag = True


def parse(d, base, start, tempo=120):
    """Run a sequence. d: bytes; base: offset the u24 jump targets are
    relative to; start: offset of the first command of track 0.
    -> (notes, tempo map [(tick, bpm)])"""
    notes = []
    tempos = [(0, tempo)]
    vars_ = {}
    tracks = [_Track(0, start)]
    max_ticks = int(MAX_SECONDS * tempo * TICKS_PER_BEAT / 60.0 * 2)
    ops = 0
    ti = 0
    while ti < len(tracks) and ops < MAX_OPS:
        t = tracks[ti]
        ti += 1
        while not t.done and ops < MAX_OPS and t.tick < max_ticks:
            ops += 1
            if t.pos >= len(d):
                t.done = True
                break
            op = d[t.pos]
            t.pos += 1
            override = None            # value from a prefix (rand / var)
            skip = False
            while 0xA0 <= op <= 0xA5:
                if op == 0xA0:         # random value between two s16
                    lo, hi = _s16(d, t.pos), _s16(d, t.pos + 2)
                    t.pos += 4
                    override = (lo + hi) // 2
                elif op == 0xA1:       # a variable's value
                    override = vars_.get(d[t.pos], 0)
                    t.pos += 1
                elif op == 0xA2:       # only if the compare flag is set
                    skip = not t.flag
                else:
                    t.done = True
                    break
                op = d[t.pos]
                t.pos += 1
            if t.done:
                break

            def arg_u8():
                nonlocal override
                if override is not None:
                    v, override = override, None
                    return v
                v = d[t.pos]
                t.pos += 1
                return v

            def arg_s16():
                nonlocal override
                if override is not None:
                    v, override = override, None
                    return v
                v = _s16(d, t.pos)
                t.pos += 2
                return v

            def arg_var():
                nonlocal override
                if override is not None:
                    v, override = override, None
                    return v
                v, t.pos = _varlen(d, t.pos)
                return v

            if op < 0x80:
                key = op
                vel = arg_u8()
                length = arg_var()
                if not skip:
                    n = Note()
                    n.track, n.tick, n.length = t.no, t.tick, length
                    n.key = key + t.transpose
                    n.vel, n.prg = vel, t.prg
                    n.vol = t.vol * t.expr / (127.0 * 127.0)
                    n.bend, n.bend_range, n.sweep = t.bend, t.bend_range, t.sweep
                    n.attack, n.decay, n.sustain, n.release = t.attack, t.decay, t.sustain, t.release
                    notes.append(n)
                    if t.notewait:
                        t.tick += length
                continue
            if op == 0x80:
                w = arg_var()
                if not skip:
                    t.tick += w
            elif op == 0x81:
                v = arg_var()
                if not skip:
                    t.prg = v
            elif op == 0x88:                       # open track
                no = d[t.pos]
                off = _u24(d, t.pos + 1)
                t.pos += 4
                if not skip and len(tracks) < 16:
                    nt = _Track(no, base + off)
                    nt.tick = t.tick
                    tracks.append(nt)
            elif op == 0x89:                       # jump
                off = _u24(d, t.pos)
                t.pos += 3
                if not skip:
                    t.pos = base + off
            elif op == 0x8A:                       # call
                off = _u24(d, t.pos)
                t.pos += 3
                if not skip:
                    t.stack.append(t.pos)
                    t.pos = base + off
            elif op == 0xFD:                       # return
                if not skip:
                    if not t.stack:
                        t.done = True
                    else:
                        t.pos = t.stack.pop()
            elif op == 0xFF:
                if not skip:
                    t.done = True
            elif op == 0xFE:                       # allocate tracks (mask)
                t.pos += 2
            elif op == 0xD4:                       # loop start
                n = arg_u8()
                if not skip:
                    t.loops.append([t.pos, n])
            elif op == 0xFC:                       # loop end
                if not skip and t.loops:
                    lp = t.loops[-1]
                    if lp[1] == 0:                 # endless: bounded by max_ticks
                        t.pos = lp[0]
                    elif lp[1] > 1:
                        lp[1] -= 1
                        t.pos = lp[0]
                    else:
                        t.loops.pop()
            elif 0xB0 <= op <= 0xBF:               # variable ops: u8 var, s16 value
                var = d[t.pos]
                t.pos += 1
                val = arg_s16()
                if skip:
                    continue
                cur = vars_.get(var, 0)
                if op == 0xB0: cur = val
                elif op == 0xB1: cur += val
                elif op == 0xB2: cur -= val
                elif op == 0xB3: cur *= val
                elif op == 0xB4 and val: cur = int(cur / val)
                elif op == 0xB5: cur = cur << val if val >= 0 else cur >> -val
                elif op == 0xB7: cur &= val
                elif op == 0xB8: cur |= val
                elif op == 0xB9: cur ^= val
                elif op == 0xBB and val: cur = cur % val
                elif op == 0xBC: t.flag = cur == val
                elif op == 0xBD: t.flag = cur >= val
                elif op == 0xBE: t.flag = cur > val
                elif op == 0xBF: t.flag = cur <= val
                if op < 0xBC:
                    vars_[var] = cur
            elif 0xC0 <= op <= 0xDF:
                v = arg_u8()
                if skip:
                    continue
                if op == 0xC1: t.vol = v
                elif op == 0xC3: t.transpose = v - 256 if v > 127 else v
                elif op == 0xC4: t.bend = v - 256 if v > 127 else v
                elif op == 0xC5: t.bend_range = v
                elif op == 0xC7: t.notewait = bool(v)
                elif op == 0xC8: t.tie = bool(v)
                elif op == 0xD0: t.attack = v
                elif op == 0xD1: t.decay = v
                elif op == 0xD2: t.sustain = v
                elif op == 0xD3: t.release = v
                elif op == 0xD5: t.expr = v
            elif 0xE0 <= op <= 0xE3:
                v = arg_s16()
                if skip:
                    continue
                if op == 0xE1:
                    tempos.append((t.tick, v))
                elif op == 0xE3:
                    t.sweep = v
            else:
                t.done = True                      # unknown command: stop this track
    return notes, tempos


def tick_seconds(tempos, tick):
    """Seconds at a tick, through the tempo changes (sorted by tick)."""
    t = 0.0
    last_tick, bpm = 0, tempos[0][1]
    for tk, b in sorted(tempos[1:]):
        if tk >= tick:
            break
        t += (tk - last_tick) * 60.0 / (bpm * TICKS_PER_BEAT)
        last_tick, bpm = tk, b
    return t + (tick - last_tick) * 60.0 / (bpm * TICKS_PER_BEAT)


# ---------------------------------------------------------------- rendering

def _env_time(v, fast):
    """Envelope time from a 0..127 parameter (127 = instant for attack /
    release rates). An approximation of the NW4R tables: exponential in the
    parameter."""
    v = max(0, min(127, v))
    return fast * (2.0 ** ((127 - v) / 12.0) - 1.0) / 40.0


def _sample_index(nibble):
    """DSP-ADPCM nibble position -> PCM sample index."""
    return (nibble // 16) * 14 + max(0, nibble % 16 - 2)


def render(notes, tempos, region_for, decode, rate=32000):
    """Mix the notes into mono 16-bit PCM.
    region_for(prg, key) -> dict like brsar.bank_region (or None)
    decode(wave dict) -> list of int PCM samples
    -> (rate, [int16])"""
    if not notes:
        return rate, []
    end = 0.0
    waves = {}
    prepared = []
    for n in notes:
        r = region_for(n.prg, n.key)
        if not r:
            continue
        w = r["wave"]
        wid = id(w)
        if wid not in waves:
            waves[wid] = decode(w)
        start = tick_seconds(tempos, n.tick)
        dur = tick_seconds(tempos, n.tick + n.length) - start
        a = n.attack if n.attack is not None else r["attack"]
        de = n.decay if n.decay is not None else r["decay"]
        su = n.sustain if n.sustain is not None else r["sustain"]
        rl = n.release if n.release is not None else r["release"]
        rel = _env_time(rl, 1.5)
        pcm_len = len(waves[wid])
        if not w["loop"] and pcm_len > 1:
            # a one-shot sample is not cut by a short note: it plays to its end
            ratio0 = (w["rate"] / rate) * 2.0 ** ((n.key - r["orig_key"]) / 12.0) * (r.get("pitch") or 1.0)
            dur = max(dur, pcm_len / max(ratio0, 1e-6) / rate)
        prepared.append((n, r, w, waves[wid], start, dur, a, de, su, rel))
        end = max(end, start + dur + rel)
    total = int(min(end, 8.0) * rate) + 1
    mix = [0.0] * total
    for n, r, w, pcm, start, dur, a, de, su, rel in prepared:
        if not pcm:
            continue
        atk = _env_time(a, 1.0)
        dec = _env_time(de, 1.0)
        sus = su / 127.0
        gain = (n.vel / 127.0) * n.vol * (r["volume"] / 127.0)
        loop = bool(w["loop"])
        loop_start = _sample_index(w.get("loop_start", 0)) if loop else 0
        ls = max(0, min(len(pcm) - 1, loop_start))
        base_key = r["orig_key"]
        i0 = int(start * rate)
        nsamp = int((dur + rel) * rate)
        pos = 0.0
        for i in range(nsamp):
            t = i / rate
            if i0 + i >= total:
                break
            # pitch: key + bend + sweep decaying to 0 over the note (sweep is
            # in 1/64 semitone steps per the sequence data)
            semis = n.key - base_key + n.bend / 127.0 * n.bend_range
            if n.sweep and dur > 0:
                semis += n.sweep / 64.0 * max(0.0, 1.0 - t / dur)
            ratio = (w["rate"] / rate) * 2.0 ** (semis / 12.0) * (r.get("pitch") or 1.0)
            # envelope
            if t < atk:
                e = t / atk if atk > 0 else 1.0
            elif t < atk + dec:
                e = 1.0 - (1.0 - sus) * ((t - atk) / dec) if dec > 0 else sus
            else:
                e = sus
            if t >= dur:
                e *= max(0.0, 1.0 - (t - dur) / rel) if rel > 0 else 0.0
            ip = int(pos)
            if ip >= len(pcm) - 1:
                if loop and len(pcm) - ls > 1:
                    pos = ls + (pos - ls) % (len(pcm) - ls)
                    ip = int(pos)
                else:
                    break
            frac = pos - ip
            v = pcm[ip] * (1 - frac) + pcm[min(ip + 1, len(pcm) - 1)] * frac
            mix[i0 + i] += v * e * gain
            pos += ratio
    peak = max((abs(v) for v in mix), default=0.0)
    scale = 1.0 if peak <= 32767 else 32767.0 / peak
    return rate, [int(max(-32768, min(32767, v * scale))) for v in mix]
