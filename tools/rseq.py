#!/usr/bin/env python3
"""
rseq.py - plays the game's sequenced sound effects (RSEQ on RBNK) into PCM.

Nearly all of NSMBW's effects are short sequences: notes on instruments, with
envelopes, pitch sweeps, vibrato and several tracks at once. This runs the
sequence one millisecond at a time, the way the console's sound library
(NW4R) does, and mixes the voices to one 16-bit mono buffer.

The command set is the Wii one. It looks like the DS's (SSEQ) but differs:
0xB0-0xB6 are timebase / envelope hold / ... there, and the variable commands
sit behind the 0xF0 prefix.

The player takes plain bytes, so it is tested without the game
(tests/rseq_test.py). It needs region(prg, key) -> dict (brsar.bank_region)
and a decoder for waves.
"""
import math
import random
import struct

RATE = 32000
MAX_SECONDS = 4.0
SILENT = -904.0                      # envelope floor, in 0.1 dB

# attack parameters 109..127, as amplitude factors out of 255
_ATTACK_TAIL = (0, 1, 5, 14, 26, 38, 51, 63, 73, 84, 92, 100, 109, 116, 123, 127, 132, 137, 143)


def attack_factor(a):
    """What the envelope's level (in dB) is multiplied by each millisecond."""
    a = max(0, min(127, a))
    c = 254 - a if a < 109 else _ATTACK_TAIL[127 - a]
    return (c / 255.0) ** (1 / 5.02) if c else 0.0


def fall_rate(r):
    """Decay / release: 0.1 dB per millisecond."""
    r = max(0, min(127, r))
    if r == 127:
        return 65535.0
    if r == 126:
        return 24.0
    if r < 50:
        return (2 * r + 1) / 128.0 / 5.0
    return 60.0 / (126 - r) / 5.0


def sustain_level(s):
    """0.1 dB."""
    return max(-723.0, 400.0 * math.log10(s / 127.0)) if s > 0 else -723.0


def _s8(v):
    return v - 256 if v > 127 else v


def _sample_index(nibble):
    """DSP-ADPCM nibble position -> PCM sample index."""
    return (nibble // 16) * 14 + max(0, nibble % 16 - 2)


class _Moving:
    """A track value that can glide to its target over some ticks."""
    def __init__(self, v):
        self.v = self.start = self.to = v
        self.n = self.t = 0

    def set(self, v, ticks=0):
        self.start, self.to, self.t, self.n = self.v, v, 0, max(0, ticks)
        if not self.n:
            self.v = v

    def tick(self):
        if self.t < self.n:
            self.t += 1
            self.v = self.start + (self.to - self.start) * self.t / self.n


class _Track:
    def __init__(self, no, pos):
        self.no, self.pos = no, pos
        self.wait = 0
        self.finish_wait = None      # a voice the track waits for
        self.done = False
        self.prg = self.transpose = 0
        self.vol, self.vol2, self.bend = _Moving(127), _Moving(127), _Moving(0)
        self.bend_range = 2
        self.sweep = 0
        self.notewait, self.tie, self.mute, self.damper = True, False, False, False
        self.vel_range = 127
        self.porta, self.porta_key, self.porta_time = False, 60, 0
        self.env = [None] * 4        # attack decay sustain release overrides
        self.hold = None
        self.mod = [0, 16, 0, 1, 0]  # depth speed type range delay
        self.stack = []
        self.flag = True
        self.voice = None            # the voice a tie carries on
        self.vars = [-1] * 16


class _Voice:
    def __init__(self, tr, key, vel, length, r, pcm):
        self.tr, self.key, self.r, self.pcm = tr, key, r, pcm
        w = r["wave"]
        self.loop = bool(w["loop"])
        self.ls = max(0, min(len(pcm) - 1, _sample_index(w.get("loop_start", 0)))) if self.loop else 0
        self.pos = 0.0
        self.level = SILENT
        self.stage = 0               # attack hold decay sustain release
        self.held = 0
        self.dead = False
        self.ms = 0
        env = [t if t is not None else r[k] for t, k in zip(tr.env, ("attack", "decay", "sustain", "release"))]
        self.atk, self.dec = attack_factor(env[0]), fall_rate(env[1])
        self.sus, self.rel = sustain_level(env[2]), fall_rate(env[3])
        h = tr.hold if tr.hold is not None else r.get("hold", 0)
        self.hold_ms = (h + 1) ** 2 / 4.0 if h else 0.0
        self.set_note(key, vel, length, tr.tie)

    def set_note(self, key, vel, length, tied):
        tr = self.tr
        self.key = key
        self.gain = (vel / 127.0) ** 2 * (self.r["volume"] / 127.0) ** 2
        self.left = length if length > 0 and not tied else None
        # a tied note sounds on, but glides to its key over its own length all the same
        self.length, self.age = max(1, length), 0
        self.sweep, self.sweep_ms = tr.sweep / 64.0, None
        if tr.porta:
            d = tr.porta_key - key
            self.sweep += d
            if tr.porta_time:
                self.sweep_ms = tr.porta_time ** 2 * abs(self.sweep) / 2048.0 * 5.0

    def note_off(self):
        # some instruments ignore the end of the note and play to the end
        if not self.r.get("no_noteoff") and self.stage < 4:
            self.stage = 4

    def tick(self):
        self.age += 1
        if self.left is not None:
            self.left -= 1
            if self.left <= 0:
                self.left = None
                self.note_off()

    def envelope(self):
        """One millisecond on; returns the level's amplitude."""
        if self.stage == 0:
            self.level *= self.atk
            if self.level > -0.3125:
                self.level, self.stage = 0.0, 1
        elif self.stage == 1:
            self.held += 1
            if self.held >= self.hold_ms:
                self.stage = 2
        elif self.stage == 2:
            self.level -= self.dec
            if self.level <= self.sus:
                self.level, self.stage = self.sus, 3
        elif self.stage == 4:
            self.level -= self.rel
        if self.stage >= 2 and self.level <= SILENT:
            self.dead = True
        return 10.0 ** (self.level / 200.0)

    def mix(self, out, at, rate, master):
        tr, r = self.tr, self.r
        amp = self.envelope()
        self.ms += 1
        semis = self.key - r["orig_key"] + tr.bend.v / 128.0 * tr.bend_range
        if self.sweep:
            if self.sweep_ms is not None:
                left = max(0.0, 1.0 - self.ms / self.sweep_ms) if self.sweep_ms > 0 else 0.0
            else:
                left = max(0.0, 1.0 - self.age / self.length)
            semis += self.sweep * left
        depth, speed, kind, rng, delay = tr.mod
        if depth and self.ms >= delay * 5:
            lfo = math.sin(2 * math.pi * speed * 0.390625 * (self.ms - delay * 5) / 1000.0) * depth / 128.0 * rng
            if kind == 0:
                semis += lfo
            elif kind == 1:
                amp *= 10.0 ** (lfo * 6.0 / 20.0)
        amp *= self.gain * master * (tr.vol.v / 127.0) ** 2 * (tr.vol2.v / 127.0) ** 2
        if tr.mute:
            amp = 0.0
        step = r["wave"]["rate"] / rate * 2.0 ** (semis / 12.0) * (r.get("pitch") or 1.0)
        pcm, n, pos, ls, loop = self.pcm, len(self.pcm), self.pos, self.ls, self.loop
        for i in range(at, min(at + rate // 1000, len(out))):
            if pos >= n:
                if not loop:
                    self.dead = True
                    break
                pos = ls + (pos - ls) % (n - ls)
            k = int(pos)
            nxt = pcm[k + 1] if k + 1 < n else (pcm[ls] if loop else 0)
            out[i] += (pcm[k] + (nxt - pcm[k]) * (pos - k)) * amp
            pos += step
        self.pos = pos


class Player:
    def __init__(self, d, base, start, region_for, decode, variables=None, seed=0):
        self.d, self.base = d, base
        self.region_for, self.decode = region_for, decode
        self.tempo, self.timebase, self.main_vol = 120, 48, 127
        self.tracks = {0: _Track(0, start)}
        self.vars = [-1] * 32
        for k, v in (variables or {}).items():
            self.vars[k] = v
        self.voices = []
        self.rng = random.Random(seed)
        self.odd = set()             # commands met but not played
        self.notes = []              # (ms, track, key, velocity, ticks, program)
        self.ms = 0

    # ---- reading arguments
    def _u8(self, t):
        t.pos += 1
        return self.d[t.pos - 1]

    def _u16(self, t):
        t.pos += 2
        return struct.unpack_from(">H", self.d, t.pos - 2)[0]

    def _s16(self, t):
        t.pos += 2
        return struct.unpack_from(">h", self.d, t.pos - 2)[0]

    def _u24(self, t):
        t.pos += 3
        return int.from_bytes(self.d[t.pos - 3:t.pos], "big")

    def _varlen(self, t):
        v = 0
        while True:
            b = self._u8(t)
            v = v << 7 | b & 0x7F
            if not b & 0x80:
                return v

    def _var(self, t, i):
        return t.vars[i - 32] if 32 <= i < 48 else self.vars[i] if i < 32 else 0

    def _set_var(self, t, i, v):
        v = (int(v) + 0x8000) % 0x10000 - 0x8000
        if 32 <= i < 48:
            t.vars[i - 32] = v
        elif i < 32:
            self.vars[i] = v

    def _arg(self, t, kind):
        if kind == "rand":
            lo, hi = self._s16(t), self._s16(t)
            return self.rng.randint(min(lo, hi), max(lo, hi))
        if kind == "var":
            return self._var(t, self._u8(t))
        return {"u8": self._u8, "s16": self._s16, "varlen": self._varlen}[kind](t)

    # ---- one command
    def _note(self, t, key, vel, length):
        key = max(0, min(127, key + t.transpose))
        vel = max(0, min(127, vel)) * t.vel_range // 127
        self.notes.append((self.ms, t.no, key, vel, length, t.prg))
        v = t.voice
        if t.tie and v and not v.dead and v.stage < 4:
            v.set_note(key, vel, length, True)
        else:
            r = self.region_for(t.prg, key)
            pcm = self.decode(r["wave"]) if r else None
            v = None
            if pcm:
                v = _Voice(t, key, vel, length, r, pcm)
                self.voices.append(v)
            t.voice = v
        t.porta_key = key
        if t.notewait:
            t.wait = length
            if length == 0 and v:
                t.finish_wait = v

    def _command(self, t):
        op = self._u8(t)
        run, kind, glide = True, None, None
        if op == 0xA2:
            run = t.flag
            op = self._u8(t)
        if 0xA3 <= op <= 0xA5:
            glide = {0xA3: "s16", 0xA4: "rand", 0xA5: "var"}[op]
            op = self._u8(t)
        if op in (0xA0, 0xA1):
            kind = "rand" if op == 0xA0 else "var"
            op = self._u8(t)

        if op < 0x80:
            vel = self._u8(t)
            length = self._arg(t, kind or "varlen")
            if run:
                self._note(t, op, vel, max(0, length))
        elif op == 0x80:
            n = self._arg(t, kind or "varlen")
            if run:
                t.wait = max(0, n)
        elif op == 0x81:
            n = self._arg(t, kind or "varlen")
            if run:
                t.prg = n
        elif op == 0x88:
            no, off = self._u8(t), self._u24(t)
            if run and no != t.no:
                self.tracks[no] = _Track(no, self.base + off)
        elif op == 0x89:
            off = self._u24(t)
            if run:
                t.pos = self.base + off
        elif op == 0x8A:
            off = self._u24(t)
            if run and len(t.stack) < 8:
                t.stack.append(("call", t.pos, 0))
                t.pos = self.base + off
        elif 0xB0 <= op <= 0xDF:
            v = self._arg(t, kind or "u8")
            ticks = self._arg(t, glide) if glide else 0
            if run:
                self._param(t, op, v, ticks)
        elif 0xE0 <= op <= 0xEF:
            v = self._arg(t, kind or "s16")
            if not run:
                pass
            elif op == 0xE0:
                t.mod[4] = v
            elif op == 0xE1:
                self.tempo = max(1, v)
            elif op == 0xE3:
                t.sweep = v
            else:
                self.odd.add(op)
        elif op == 0xF0:
            sub = self._u8(t)
            if sub >= 0xE0:                          # a call into the game's code
                self._arg(t, kind or "s16")
                self.odd.add(0xF000 | sub)
            else:
                i = self._u8(t)
                v = self._arg(t, kind or "s16")
                if run:
                    self._variable(t, sub, i, v)
        elif op == 0xFC:
            if run and t.stack and t.stack[-1][0] == "loop":
                _, pos, n = t.stack.pop()
                if n != 1:                           # 0 repeats for ever
                    t.stack.append(("loop", pos, n - 1 if n else 0))
                    t.pos = pos
        elif op == 0xFD:
            if run:
                while t.stack and t.stack[-1][0] != "call":
                    t.stack.pop()
                if t.stack:
                    t.pos = t.stack.pop()[1]
                else:
                    t.done = True
        elif op == 0xFE:
            self._u16(t)
        elif op == 0xFF:
            if run:
                t.done = True
        else:
            self.odd.add(op)
            t.done = True

    def _param(self, t, op, v, ticks):
        if op == 0xB0: self.timebase = max(1, v)
        elif op == 0xB1: t.hold = v
        elif op == 0xB3: t.vel_range = v
        elif op == 0xC1: t.vol.set(v, ticks)
        elif op == 0xC2: self.main_vol = v
        elif op == 0xC3: t.transpose = _s8(v)
        elif op == 0xC4: t.bend.set(_s8(v), ticks)
        elif op == 0xC5: t.bend_range = v
        elif op == 0xC7: t.notewait = bool(v)
        elif op == 0xC8:
            t.tie = bool(v)
            if t.voice:
                t.voice.note_off()
            t.voice = None
        elif op == 0xC9: t.porta_key, t.porta = v + t.transpose, True
        elif 0xCA <= op <= 0xCD: t.mod[op - 0xCA] = v
        elif op == 0xCE: t.porta = bool(v)
        elif op == 0xCF: t.porta_time = v
        elif 0xD0 <= op <= 0xD3: t.env[op - 0xD0] = v if v <= 127 else None
        elif op == 0xD4: t.stack.append(("loop", t.pos, v))
        elif op == 0xD5: t.vol2.set(v, ticks)
        elif op == 0xDD: t.mute = v != 0
        elif op in (0xC0, 0xC6, 0xD6, 0xD7, 0xD9, 0xDA, 0xDB, 0xDC, 0xDE, 0xB2):
            pass                                     # panning, priority, reverb sends
        else:
            self.odd.add(op)

    def _variable(self, t, sub, i, v):
        c = self._var(t, i)
        if sub == 0x86:
            c = self.rng.randint(min(0, v), max(0, v))
        elif 0x90 <= sub <= 0x95:
            t.flag = (c == v, c >= v, c > v, c <= v, c < v, c != v)[sub - 0x90]
            return
        elif sub in (0x84, 0x8B) and v == 0:
            return
        elif 0x80 <= sub <= 0x8B:
            c = (lambda: v, lambda: c + v, lambda: c - v, lambda: c * v, lambda: int(c / v),
                 lambda: c << v if v >= 0 else c >> -v, None, lambda: c & v, lambda: c | v,
                 lambda: c ^ v, lambda: ~v, lambda: int(math.fmod(c, v)))[sub - 0x80]()
        else:
            self.odd.add(0xF000 | sub)
            return
        self._set_var(t, i, c)

    # ---- time
    def _tick(self):
        for v in self.voices:
            v.tick()
        for no in sorted(self.tracks):
            t = self.tracks[no]
            if t.done:
                continue
            for m in (t.vol, t.vol2, t.bend):
                m.tick()
            if t.finish_wait:
                if not t.finish_wait.dead:
                    continue
                t.finish_wait = None
            if t.wait > 0:
                t.wait -= 1
                if t.wait > 0:
                    continue
            for _ in range(2000):
                if t.done or t.wait > 0 or t.finish_wait or t.pos >= len(self.d):
                    t.done = t.done or t.pos >= len(self.d)
                    break
                self._command(t)
            else:
                t.done = True                        # a loop without any wait

    def play(self, seconds=MAX_SECONDS, rate=RATE):
        """-> list of float samples, up to the end of the last voice."""
        out = [0.0] * int(seconds * rate)
        per = rate // 1000
        ticks = 1.0
        while self.ms * per < len(out):
            while ticks >= 1.0:
                ticks -= 1.0
                self._tick()
            master = (self.main_vol / 127.0) ** 2
            for v in self.voices:
                v.mix(out, self.ms * per, rate, master)
            self.voices = [v for v in self.voices if not v.dead]
            self.ms += 1
            if not self.voices and all(t.done for t in self.tracks.values()):
                break
            ticks += self.tempo * self.timebase / 60000.0
        return out[:self.ms * per]


def to_pcm(samples, gain=1.0, fade=0):
    """Floats -> 16-bit; `fade` samples at the end fade out."""
    s = [v * gain for v in samples]
    for i in range(min(fade, len(s))):
        s[len(s) - 1 - i] *= i / fade
    peak = max((abs(v) for v in s), default=0.0)
    k = 32767.0 / peak if peak > 32767 else 1.0
    out = [int(v * k) for v in s]
    while out and abs(out[-1]) < 8:
        out.pop()
    return out
