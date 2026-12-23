"""The game's pictures drawn into an update (source/homeart.c), on a made-up CIA.
Usage: homeart_test.py <built homeart_test.c> <folder>"""
import hashlib
import os
import struct
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from lz11 import decompress  # noqa: E402
from openbanner import reopen, store  # noqa: E402


def sha(b):
    return hashlib.sha256(b).digest()


def pad(b):
    return b + bytes(-len(b) % 64)


def cia():
    model = bytes(i * 7 & 255 for i in range(0x11580))
    first = bytearray(b"CBMD" + bytes(0x84))
    packed = store(model)
    struct.pack_into("<I", first, 8, 0x88)
    struct.pack_into("<I", first, 0x84, 0x88 + len(packed))
    banner = reopen(bytes(first) + packed + b"CWAVsound")
    sound = struct.unpack_from("<I", banner, 0x84)[0]
    assert banner[sound:] == b"CWAVsound" and sound % 32 == 0 and decompress(banner[0x88:sound]) == model
    icon = b"SMDH" + bytes(0x36BC)
    body, table = b"", b""
    for name, data in ((b".code", b"program"), (b"banner", banner), (b"icon", icon)):
        body += bytes(-len(body) % 512)
        table += struct.pack("<8sII", name, len(body), len(data))
        body += data
    exefs = table.ljust(0x200, b"\0") + body
    exefs += bytes(-len(exefs) % 512)
    ncch = bytearray(0xA00)
    ncch[0x100:0x104] = b"NCCH"
    ncch[0x18F] = 4
    struct.pack_into("<III", ncch, 0x1A0, 5, len(exefs) // 512, 1)
    content = bytes(ncch) + exefs
    tmd = bytearray(0x140 + 0xC4 + 64 * 36 + 48)
    struct.pack_into(">I", tmd, 0, 0x10004)
    struct.pack_into(">H", tmd, 0x140 + 0x9E, 1)
    meta = bytes(0x400) + icon
    head = struct.pack("<IHHIIIIQ", 0x2020, 0, 0, 0xA00, 0x350, len(tmd), len(meta), len(content)).ljust(0x2020, b"\0")
    return pad(head) + pad(bytes(0xA00)) + pad(bytes(0x350)) + pad(bytes(tmd)) + pad(content) + meta, content


def main():
    exe, out = sys.argv[1:3]
    whole, content = cia()
    a, b = os.path.join(out, "plain.cia"), os.path.join(out, "drawn.cia")
    with open(a, "wb") as f:
        f.write(whole)
    subprocess.run([exe, a, b], check=True)
    with open(b, "rb") as f:
        q = f.read()
    assert len(q) == len(whole)
    at_tmd = 0x2040 + 0xA00 + 0x380
    t = q[at_tmd:]
    at = at_tmd + len(pad(bytes(0x140 + 0xC4 + 64 * 36 + 48)))
    n = q[at:at + len(content)]
    info, chunk = 0x140 + 0xC4, 0x140 + 0xC4 + 64 * 36
    assert sha(n) == t[chunk + 16:chunk + 48] and sha(t[chunk:chunk + 48]) == t[info + 4:info + 36]
    assert sha(t[info:chunk]) == t[0x140 + 0xA4:0x140 + 0xC4]
    e = n[0xA00:]
    assert sha(e[:0x200]) == n[0x1C0:0x1E0]
    got = {}
    for i in (1, 2):
        name, o, s = struct.unpack_from("<8sII", e, 16 * i)
        got[name.rstrip(b"\0")] = d = e[0x200 + o:0x200 + o + s]
        assert sha(d) == e[0x200 - 32 * (i + 1):0x200 - 32 * i]
    assert q[at + len(pad(content)) + 0x400:] == got[b"icon"]
    assert struct.unpack_from("<H", got[b"icon"], 0x24C0 + 2 * (64 * (2 * 6 + 3) + 3))[0] == 0xF800      # the middle: red
    assert struct.unpack_from("<H", got[b"icon"], 0x24C0)[0] & 31 > 25                                  # a corner: sky
    d = got[b"banner"]
    m = decompress(d[0x88:struct.unpack_from("<I", d, 0x84)[0]])
    assert struct.unpack_from("<H", m, 0x1580 + 2 * 64 * (32 * 8 + 16))[0] == 0xF00F                    # red, solid
    assert m[0x1580:0x1582] == b"\0\0" and m[:0x1580] == bytes(i * 7 & 255 for i in range(0x1580))
    print("homeart ok")


if __name__ == "__main__":
    main()
