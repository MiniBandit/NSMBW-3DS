#!/usr/bin/env python3
"""
brstm.py - decode a Wii BRSTM stream (DSP-ADPCM or PCM16) to 16-bit PCM.

Format (RSTM): file header, then HEAD / ADPC / DATA chunks.
HEAD has three parts reached through offsets at HEAD+0x0C/0x14/0x1C
(relative to HEAD+8): stream info, track info, channel info. DSP-ADPCM data
is interleaved in blocks: for every block, each channel's block_size bytes
in turn (the last block uses last_block_size, padded to last_block_padded).

Usage as a module:
    info, channels = decode(path)   # channels: list of lists of int16
"""

import struct
import sys


def _clamp16(v):
    return -32768 if v < -32768 else (32767 if v > 32767 else v)


def decode_dsp(data, coefs, nsamples, hist1=0, hist2=0):
    """Decode nsamples of one channel of Nintendo DSP-ADPCM."""
    out = []
    pos = 0
    while len(out) < nsamples and pos < len(data):
        ps = data[pos]
        pos += 1
        scale = 1 << (ps & 0xF)
        ci = (ps >> 4) & 7
        c1, c2 = coefs[ci * 2], coefs[ci * 2 + 1]
        for i in range(14):
            if len(out) >= nsamples:
                break
            byte = data[pos + i // 2]
            nib = (byte >> 4) if i % 2 == 0 else (byte & 0xF)
            if nib >= 8:
                nib -= 16
            s = ((nib * scale) << 11) + 1024 + c1 * hist1 + c2 * hist2
            s = _clamp16(s >> 11)
            out.append(s)
            hist2, hist1 = hist1, s
        pos += 7
    return out


def decode(path):
    d = open(path, "rb").read()
    if d[:4] != b"RSTM":
        raise ValueError("not an RSTM file")
    head_off = struct.unpack_from(">I", d, 0x10)[0]
    data_off = struct.unpack_from(">I", d, 0x20)[0]
    base = head_off + 8
    p1, = struct.unpack_from(">I", d, head_off + 0x0C)
    p3, = struct.unpack_from(">I", d, head_off + 0x1C)
    s = base + p1
    codec, loop_flag, nch = d[s], d[s + 1], d[s + 2]
    rate, = struct.unpack_from(">H", d, s + 4)
    (loop_start, nsamples, _dataoff, nblocks, block_size, spb, last_size,
     last_samples, last_padded) = struct.unpack_from(">9I", d, s + 8)
    info = dict(codec=codec, loop=bool(loop_flag), channels=nch, rate=rate,
                loop_start=loop_start, samples=nsamples, blocks=nblocks,
                block_size=block_size, last_size=last_size,
                last_padded=last_padded)

    # channel info: table of offsets to per-channel entries
    c = base + p3
    cnt = d[c]
    coefs_all = []
    for ch in range(cnt):
        eoff, = struct.unpack_from(">I", d, c + 4 + ch * 8 + 4)
        e = base + eoff
        aoff, = struct.unpack_from(">I", d, e + 4)
        a = base + aoff
        coefs_all.append(list(struct.unpack_from(">16h", d, a)))

    # de-interleave
    payload_start = data_off + 0x20
    streams = [bytearray() for _ in range(nch)]
    pos = payload_start
    for b in range(nblocks):
        last = (b == nblocks - 1)
        size = last_size if last else block_size
        step = last_padded if last else block_size
        for ch in range(nch):
            streams[ch] += d[pos:pos + size]
            pos += step

    if codec == 2:
        chans = [decode_dsp(streams[ch], coefs_all[ch], nsamples)
                 for ch in range(nch)]
    elif codec == 1:
        chans = [list(struct.unpack(f">{len(st)//2}h", bytes(st)))[:nsamples]
                 for st in streams]
    else:
        raise ValueError(f"unsupported codec {codec}")
    return info, chans


if __name__ == "__main__":
    info, ch = decode(sys.argv[1])
    print(info, [len(x) for x in ch])
