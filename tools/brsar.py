#!/usr/bin/env python3
"""brsar.py - read sound effects out of the game's sound archive (BRSAR).

Finds a sound by name (SYMB), follows INFO to its wave-sound file (RWSD) and
the group it is stored in, then pulls the wave out of the group's wave
archive (RWAR -> RWAV): DSP-ADPCM, the codec the 3DS DSP plays natively.
"""
import struct, sys

def u8(d, o): return d[o]
def u16(d, o): return struct.unpack_from(">H", d, o)[0]
def u32(d, o): return struct.unpack_from(">I", d, o)[0]
def s32(d, o): return struct.unpack_from(">i", d, o)[0]


class Brsar:
    def __init__(self, path):
        d = self.d = open(path, "rb").read()
        assert d[:4] == b"RSAR"
        self.symb, self.info, self.file = u32(d, 0x10), u32(d, 0x18), u32(d, 0x20)
        self._names()
        self._info()

    def ref(self, base, o):
        """NW4R data reference: (isOffset, type, value) -> absolute offset."""
        return base + u32(self.d, o + 4) if self.d[o] else None

    def _names(self):
        d, b = self.d, self.symb + 8
        tab = b + u32(d, b)
        n = u32(d, tab)
        self.names = []
        for i in range(n):
            o = b + u32(d, tab + 4 + 4 * i)
            e = d.index(b"\0", o)
            self.names.append(d[o:e].decode("ascii", "replace"))

    def _info(self):
        d, b = self.d, self.info + 8
        snd = self.ref(b, b)
        files = self.ref(b, b + 0x18)
        groups = self.ref(b, b + 0x20)
        self.sounds = {}
        self.volume = {}      # sound -> 0..127
        self.seq_bank = {}
        self.streams = {}     # sound -> name of its stream file
        banks = self.ref(b, b + 8)
        self.bank_file = []
        for i in range(u32(d, banks)):
            o = self.ref(b, banks + 4 + 8 * i)
            self.bank_file.append(u32(d, o + 4))
        for i in range(u32(d, snd)):
            o = self.ref(b, snd + 4 + 8 * i)
            sid, fid = u32(d, o), u32(d, o + 4)
            stype = d[o + 0x16]
            det = self.ref(b, o + 0x18)
            idx = u32(d, det) if det else 0
            name = self.names[sid] if sid < len(self.names) else f"#{i}"
            self.sounds[name] = (fid, stype, idx)
            self.volume[name] = d[o + 0x14]
            if stype == 2:
                e = self.ref(b, self.ref(b, files + 4 + 8 * fid) + 0xC)
                if e:
                    self.streams[name] = d[e:d.index(b"\0", e)].decode("ascii").split("/")[-1].removesuffix(".brstm")
            if stype == 1 and det:
                self.seq_bank[name] = u32(d, det + 4)
        self.items = {}   # file id -> (rwsd offset, size, rwar offset, size)
        for i in range(u32(d, groups)):
            g = self.ref(b, groups + 4 + 8 * i)
            goff, gwave = u32(d, g + 0x10), u32(d, g + 0x18)
            tab = self.ref(b, g + 0x20)
            for k in range(u32(d, tab)):
                it = self.ref(b, tab + 4 + 8 * k)
                fid, off, size, woff, wsize = struct.unpack_from(">5I", d, it)
                self.items.setdefault(fid, (goff + off, size, gwave + woff, wsize))

    def wave_of(self, name):
        """-> dict(rate, loop, data, coefs, ps, h1, h2, nsamples) for a WAVE sound."""
        fid, stype, idx = self.sounds[name]
        if stype != 3 or fid not in self.items:
            return None
        d = self.d
        roff, rsize, aoff, asize = self.items[fid]
        assert d[roff:roff + 4] == b"RWSD", d[roff:roff + 4]
        data = roff + u32(d, roff + 0x10)          # DATA section
        db = data + 8
        n = u32(d, db)
        if idx >= n:
            return None
        ws = self.ref(db, db + 4 + 8 * idx)            # WaveSoundData
        notes = self.ref(db, ws + 0x10)                # note table
        note = self.ref(db, notes + 4)                 # first note
        wave_index = s32(d, note)
        # RWAR wave archive
        assert d[aoff:aoff + 4] == b"RWAR", d[aoff:aoff + 4]
        tabl = aoff + u32(d, aoff + 0x10)
        dat = aoff + u32(d, aoff + 0x18)
        cnt = u32(d, tabl + 8)
        if wave_index >= cnt:
            return None
        ent = tabl + 12 + 12 * wave_index
        woff = dat + u32(d, ent + 4)
        assert d[woff:woff + 4] == b"RWAV", d[woff:woff + 4]
        info = woff + u32(d, woff + 0x10) + 8
        wdata = woff + u32(d, woff + 0x18) + 8
        fmt, loop, nch = d[info], d[info + 1], d[info + 2]
        rate = (d[info + 3] << 16) | u16(d, info + 4)
        loop_start, loop_end = u32(d, info + 8), u32(d, info + 12)
        chtab = info + u32(d, info + 0x10)
        data_loc = u32(d, info + 0x14)
        ch0 = info + u32(d, chtab)
        doff = u32(d, ch0)
        adpcm = info + u32(d, ch0 + 4)
        if fmt != 2:
            return None
        coefs = struct.unpack_from(">16h", d, adpcm)
        ps, h1, h2 = u16(d, adpcm + 0x22), struct.unpack_from(">h", d, adpcm + 0x24)[0], struct.unpack_from(">h", d, adpcm + 0x26)[0]
        nibbles = loop_end
        nbytes = (nibbles + 1) // 2
        start = wdata + data_loc + doff if data_loc < 0x1000000 else wdata + doff
        raw = d[wdata + doff: wdata + doff + nbytes]
        nsamples = nibbles - (nibbles + 15) // 16 * 2
        return dict(rate=rate, loop=loop, data=raw, coefs=coefs, ps=ps, h1=h1, h2=h2,
                    nsamples=nsamples, nch=nch)


if __name__ == "__xmain__":
    b = Brsar(sys.argv[1])
    pat = sys.argv[2] if len(sys.argv) > 2 else "SE_"
    for n, v in b.sounds.items():
        if pat in n:
            print(n, v)


# ---------------------------------------------------------------- sequences

def _varlen(d, o):
    v = 0
    while True:
        b = d[o]; o += 1
        v = (v << 7) | (b & 0x7F)
        if not b & 0x80:
            return v, o


def seq_first_note(b, name):
    """Follow a sequenced sound effect to its first note:
    -> (bank file id, program, key, velocity)."""
    d = b.d
    fid, stype, data_off = b.sounds[name]
    bank_id = b.seq_bank[name]
    roff = b.items[fid][0]
    assert d[roff:roff + 4] == b"RSEQ", d[roff:roff + 4]
    data = roff + u32(d, roff + 0x10)
    start = data + u32(d, data + 8)
    o = start + data_off
    prg = 0
    stack = []
    for _ in range(400):
        op = d[o]; o += 1
        if op < 0x80:
            key, vel = op, d[o]; o += 1
            _, o = _varlen(d, o)
            return bank_id, prg, key, vel
        if op == 0x80:
            _, o = _varlen(d, o)
        elif op == 0x81:
            prg, o = _varlen(d, o)
        elif op == 0x88:              # open track: u8 track, u24 offset
            o += 4
        elif op == 0x89:              # jump
            o = start + int.from_bytes(d[o:o + 3], "big")
        elif op == 0x8A:              # call
            stack.append(o + 3)
            o = start + int.from_bytes(d[o:o + 3], "big")
        elif 0xB0 <= op <= 0xDF:
            o += 1
        elif 0xE0 <= op <= 0xE3:
            o += 2
        elif op == 0xFD:
            if not stack:
                return None
            o = stack.pop()
        elif op == 0xFE:
            o += 2
        elif op == 0xFF:
            return None
        elif 0xA0 <= op <= 0xA5:      # prefixes: random / variable / if
            if op == 0xA0:
                o += 4
            elif op == 0xA1:
                o += 1
        else:
            return None
    return None


def _rwar_wave(d, aoff, wave_index):
    """Wave `wave_index` of the RWAR at aoff -> dict (see Brsar.wave_of)."""
    assert d[aoff:aoff + 4] == b"RWAR", d[aoff:aoff + 4]
    tabl = aoff + u32(d, aoff + 0x10)
    dat = aoff + u32(d, aoff + 0x18)
    if wave_index >= u32(d, tabl + 8):
        return None
    ent = tabl + 12 + 12 * wave_index
    woff = dat + u32(d, ent + 4)
    assert d[woff:woff + 4] == b"RWAV", d[woff:woff + 4]
    info = woff + u32(d, woff + 0x10) + 8
    wdata = woff + u32(d, woff + 0x18) + 8
    fmt, loop, nch = d[info], d[info + 1], d[info + 2]
    rate = (d[info + 3] << 16) | u16(d, info + 4)
    loop_start, loop_end = u32(d, info + 8), u32(d, info + 12)
    chtab = info + u32(d, info + 0x10)
    ch0 = info + u32(d, chtab)
    doff = u32(d, ch0)
    adpcm = info + u32(d, ch0 + 4)
    if fmt == 1:   # uncompressed 16-bit big-endian PCM; loop points are in samples
        n = loop_end
        raw = d[wdata + doff: wdata + doff + 2 * n]
        ls = (loop_start // 14) * 16 + loop_start % 14 + 2   # as the ADPCM nibble position rseq expects
        return dict(rate=rate, loop=loop, loop_start=ls, end_nibble=loop_end, data=raw,
                    coefs=(0,) * 16, ps=0, nsamples=n, pcm16=True)
    if fmt != 2:
        return None
    coefs = struct.unpack_from(">16h", d, adpcm)
    nbytes = (loop_end + 1) // 2
    return dict(rate=rate, loop=loop, loop_start=loop_start, end_nibble=loop_end,
                data=d[wdata + doff: wdata + doff + nbytes], coefs=coefs,
                ps=u16(d, adpcm + 0x22),
                nsamples=loop_end - (loop_end + 15) // 16 * 2)


def bank_region(b, bank_id, prg, key):
    """Instrument prg of bank bank_id for a key -> dict(wave, orig_key,
    attack, decay, sustain, release, volume, pan, pitch) or None.
    Instrument parameter layout: u32 wave, u8 attack decay sustain release
    hold, u8 location, u8 noteoff, u8 alt, u8 original key, u8 volume, u8 pan,
    u8 surround, f32 pitch."""
    d = b.d
    fid = b.bank_file[bank_id]
    roff, rsize, aoff, asize = b.items[fid]
    assert d[roff:roff + 4] == b"RBNK", d[roff:roff + 4]
    data = roff + u32(d, roff + 0x10)
    base = data + 8
    n = u32(d, base)
    if prg >= n:
        return None
    ref = base + 4 + 8 * prg

    def resolve(ref):
        typ, off = d[ref + 1], u32(d, ref + 4)
        o = base + off
        if typ == 1:                       # instrument parameters
            return o
        if typ == 2:                       # key ranges
            cnt = d[o]
            keys = d[o + 1:o + 1 + cnt]
            table = o + ((1 + cnt + 3) & ~3)
            for i, k in enumerate(keys):
                if key <= k:
                    return resolve(table + 8 * i)
            return resolve(table + 8 * (cnt - 1))
        if typ == 3:                       # index table
            lo, hi = d[o], d[o + 1]
            k = min(max(key, lo), hi)
            return resolve(o + 4 + 8 * (k - lo))
        return None

    ip = resolve(ref)
    if ip is None:
        return None
    w = _rwar_wave(d, aoff, s32(d, ip))
    if w is None:
        return None
    return dict(wave=w, orig_key=d[ip + 0x0C], attack=d[ip + 4], decay=d[ip + 5],
                sustain=d[ip + 6], release=d[ip + 7], hold=d[ip + 8],
                no_noteoff=d[ip + 0x0A] == 1, volume=d[ip + 0x0D],
                pan=d[ip + 0x0E], pitch=struct.unpack_from(">f", d, ip + 0x10)[0])


def bank_wave(b, bank_id, prg, key):
    """Instrument prg of bank bank_id, key -> (wave dict, original key)."""
    r = bank_region(b, bank_id, prg, key)
    return (r["wave"], r["orig_key"]) if r else None


def seq_info(b, name):
    """-> (bank id, sequence bytes, base offset, start offset) of a sequenced sound."""
    d = b.d
    fid, stype, data_off = b.sounds[name]
    roff = b.items[fid][0]
    assert d[roff:roff + 4] == b"RSEQ", d[roff:roff + 4]
    data = roff + u32(d, roff + 0x10)
    base = data + u32(d, data + 8)
    return b.seq_bank[name], d, base, base + data_off


if __name__ == "__main__":
    b = Brsar(sys.argv[1])
    for n in sys.argv[2:]:
        r = seq_first_note(b, n)
        if r:
            bank, prg, key, vel = r
            w, ok = bank_wave(b, bank, prg, key)
            print(n, r, "wave", w and (w["rate"], w["nsamples"], round(w["nsamples"] / w["rate"], 2)), "orig key", ok)
    for n in sys.argv[2:]:
        print(n, b.sounds.get(n), b.seq_bank.get(n), seq_first_note(b, n) if n in b.seq_bank else None)
