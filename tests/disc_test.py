#!/usr/bin/env python3
"""tools/disc.py on tiny made-up discs: ISO, WBFS, RVZ and NKit give the same files, and a
damaged, foreign or wrong image is refused. No game data."""
import hashlib
import os
import struct
import sys
import tempfile
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))


# ---- a small AES, so the test runs without the pycryptodome package
def _tables():
    p = q = 1
    s = [0] * 256
    while True:
        p = p ^ (p << 1 & 0xFF) ^ (0x1B if p & 0x80 else 0)
        q ^= q << 1
        q ^= q << 2
        q ^= q << 4
        q &= 0xFF
        q ^= 0x09 if q & 0x80 else 0
        x = q
        for k in (1, 2, 3, 4):
            x ^= (q << k | q >> (8 - k)) & 0xFF
        s[p] = x ^ 0x63
        if p == 1:
            break
    s[0] = 0x63
    return s


S = _tables()
R = [S.index(i) for i in range(256)]


def mul(a, b):
    r = 0
    while b:
        if b & 1:
            r ^= a
        a = (a << 1) ^ (0x11B if a & 0x80 else 0)
        b >>= 1
    return r


M = {k: [mul(i, k) for i in range(256)] for k in (2, 3, 9, 11, 13, 14)}


class MiniAES:
    MODE_CBC = 2

    def __init__(self, key, iv):
        w = [list(key[i:i + 4]) for i in range(0, 16, 4)]
        rc = 1
        for i in range(4, 44):
            t = list(w[-1])
            if i % 4 == 0:
                t = [S[t[1]] ^ rc, S[t[2]], S[t[3]], S[t[0]]]
                rc = mul(rc, 2)
            w.append([a ^ b for a, b in zip(w[i - 4], t)])
        self.k = [sum(w[i:i + 4], []) for i in range(0, 44, 4)]
        self.iv = iv

    @staticmethod
    def new(key, _mode, iv):
        return MiniAES(key, iv)

    def enc(self, b):
        b = [x ^ y for x, y in zip(b, self.k[0])]
        for r in range(1, 11):
            b = [S[b[(i + 4 * (i % 4)) % 16]] for i in range(16)]
            if r < 10:
                b = [M[2][b[c + i]] ^ M[3][b[c + (i + 1) % 4]] ^ b[c + (i + 2) % 4] ^ b[c + (i + 3) % 4]
                     for c in (0, 4, 8, 12) for i in range(4)]
            b = [x ^ y for x, y in zip(b, self.k[r])]
        return bytes(b)

    def dec(self, b):
        for r in range(10, 0, -1):
            b = [x ^ y for x, y in zip(b, self.k[r])]
            if r < 10:
                b = [M[14][b[c + i]] ^ M[11][b[c + (i + 1) % 4]] ^ M[13][b[c + (i + 2) % 4]] ^ M[9][b[c + (i + 3) % 4]]
                     for c in (0, 4, 8, 12) for i in range(4)]
            b = [R[b[(i - 4 * (i % 4)) % 16]] for i in range(16)]
        return bytes(x ^ y for x, y in zip(b, self.k[0]))

    def encrypt(self, d):
        out, v = [], self.iv
        for i in range(0, len(d), 16):
            v = self.enc(bytes(a ^ b for a, b in zip(d[i:i + 16], v)))
            out.append(v)
        return b"".join(out)

    def decrypt(self, d):
        out, v = [], self.iv
        for i in range(0, len(d), 16):
            out.append(bytes(a ^ b for a, b in zip(self.dec(d[i:i + 16]), v)))
            v = d[i:i + 16]
        return b"".join(out)


# FIPS-197's example, so the stand-in itself is known to be right
_k = bytes(range(16))
_c = MiniAES(_k, bytes(16)).encrypt(bytes.fromhex("00112233445566778899aabbccddeeff"))
assert _c.hex() == "69c4e0d86a7b0430d8cdb78070b4c55a"
try:
    from Crypto.Cipher import AES
except ImportError:
    AES = MiniAES
    mod = types.ModuleType("Crypto.Cipher")
    mod.AES = MiniAES
    sys.modules["Crypto"] = types.ModuleType("Crypto")
    sys.modules["Crypto.Cipher"] = mod

import disc  # noqa: E402

FILES = {"Stage/01-01.arc": bytes(range(256)) * 140, "Sound/a.brsar": b"sound" * 9, "opening.bnr": b"\1\2\3", "empty": b""}
PART, DATA_AT = 0x50000, 0x20000
KEY = bytes(range(100, 116))


def game_data(game=b"SMNE01"):
    """The partition's plain data: boot block, file table, files."""
    names, rows, body = b"\0", [], b""
    at = 0x9000

    def name(n):
        nonlocal names
        o = len(names)
        names += n.encode() + b"\0"
        return o
    order = [("Stage", ["Stage/01-01.arc"]), ("Sound", ["Sound/a.brsar"]), (None, ["opening.bnr", "empty"])]
    for folder, files in order:
        if folder:
            rows.append((1 << 24 | name(folder), 0, len(rows) + 2 + len(files)))
        for f in files:
            d = FILES[f]
            rows.append((name(f.split("/")[-1]), (at + len(body)) // 4, len(d)))
            body += d + bytes(-len(d) % 4)
    fst = struct.pack(">III", 1 << 24, 0, len(rows) + 1) + b"".join(struct.pack(">III", *r) for r in rows) + names
    out = bytearray(0x9000)
    out[:6] = game
    struct.pack_into(">I", out, 0x18, disc.MAGIC)
    struct.pack_into(">II", out, 0x424, 0x8000 // 4, (len(fst) + 3) // 4)
    out[0x8000:0x8000 + len(fst)] = fst
    out += body
    return bytes(out) + bytes(-len(out) % 0x7C00)


def outside(game=b"SMNE01"):
    """Everything on the disc before the partition's data."""
    out = bytearray(PART + DATA_AT)
    out[:6], out[7] = game, 2
    struct.pack_into(">I", out, 0x18, disc.MAGIC)
    struct.pack_into(">II", out, 0x40000, 1, 0x40020 // 4)
    struct.pack_into(">II", out, 0x40020, PART // 4, 0)
    title = b"\0\1\0\0SMNE"
    out[PART + 0x1DC:PART + 0x1E4] = title
    out[PART + 0x1BF:PART + 0x1CF] = AES.new(disc.COMMON_KEY, AES.MODE_CBC, title + bytes(8)).encrypt(KEY)
    struct.pack_into(">I", out, PART + 0x2B8, DATA_AT // 4)
    return out


def iso(game=b"SMNE01"):
    out, d = bytes(outside(game)), game_data(game)
    for k in range(0, len(d), 0x7C00):
        s = d[k:k + 0x7C00]
        sums = b"".join(hashlib.sha1(s[j * 0x400:(j + 1) * 0x400]).digest() for j in range(31))
        sums = AES.new(KEY, AES.MODE_CBC, bytes(16)).encrypt(sums + bytes(0x400 - len(sums)))
        out += sums + AES.new(KEY, AES.MODE_CBC, sums[0x3D0:0x3E0]).encrypt(s)
    return out


def wbfs(image):
    block = 1 << 21
    head = bytearray(block)
    head[:4], head[8], head[9], head[12] = b"WBFS", 9, 21, 1
    for k in range(-(-len(image) // block)):
        struct.pack_into(">H", head, 0x300 + k * 2, k + 1)
    return bytes(head) + image + bytes(-len(image) % block)


def nkit():
    out = outside()
    out[0x200:0x204] = b"NKIT"
    return bytes(out) + game_data()


def rvz():
    """Stored groups of 128 KiB: the disc outside the partition, then its plain data."""
    chunk, spg = 0x20000, 4
    raw, d = bytes(outside()), game_data()
    parts = [raw[i:i + chunk] for i in range(0, len(raw), chunk)]
    nraw = len(parts)
    parts += [bytes(4) + d[i:i + spg * 0x7C00] for i in range(0, len(d), spg * 0x7C00)]
    first, count = (PART + DATA_AT) // 0x8000, len(d) // 0x7C00
    table = KEY + struct.pack(">IIII", first, count, nraw, len(parts) - nraw) + bytes(16)
    h1n, h2n = 0x48, 0xDC
    t_at = h1n + h2n
    r_at = t_at + len(table)
    g_at = r_at + 0x18
    at = g_at + 12 * len(parts)
    at += -at % 4
    groups, blob = b"", b""
    for p in parts:
        groups += struct.pack(">III", (at + len(blob)) // 4, len(p), 0)
        blob += p + bytes(-len(p) % 4)
    rows = struct.pack(">QQII", 0x80, len(raw) - 0x80, 0, nraw)
    h2 = struct.pack(">IIiI", 2, 0, 0, chunk) + raw[:0x80] + struct.pack(">IIQ", 1, 0x30, t_at) + hashlib.sha1(table).digest()
    h2 += struct.pack(">IQI", 1, r_at, len(rows)) + struct.pack(">IQI", len(parts), g_at, len(groups))
    h2 = h2.ljust(h2n, b"\0")
    h1 = struct.pack(">4sIII", b"RVZ\1", 0x01000000, 0x00030000, len(h2)) + hashlib.sha1(h2).digest()
    h1 = h1.ljust(0x34, b"\0")
    out = h1 + hashlib.sha1(h1).digest() + h2 + table + rows + groups
    return out.ljust(at, b"\0") + blob


def refused(tmp, blob, word):
    p = os.path.join(tmp, "bad.img")
    with open(p, "wb") as f:
        f.write(blob)
    try:
        disc.extract(p, os.path.join(tmp, "bad"))
    except disc.DiscError as e:
        assert word in str(e), e
    else:
        raise AssertionError(f"not refused: {word}")


with tempfile.TemporaryDirectory() as tmp:
    good = iso()
    for kind, blob in (("iso", good), ("wbfs", wbfs(good)), ("nkit.iso", nkit()), ("rvz", rvz())):
        p, out = os.path.join(tmp, "g." + kind), os.path.join(tmp, kind)
        with open(p, "wb") as f:
            f.write(blob)
        seen = []
        rev, n, total = disc.extract(p, out, lambda a, b: seen.append((a, b)))
        assert (rev, n, total) == (2, len(FILES), sum(map(len, FILES.values()))), (kind, rev, n, total)
        assert seen[-1] == (total, total)
        for name, want in FILES.items():
            with open(os.path.join(out, "files", *name.split("/")), "rb") as f:
                assert f.read() == want, (kind, name)
    hurt = bytearray(good)
    hurt[PART + DATA_AT + 0x5000] ^= 1
    refused(tmp, bytes(hurt), "damaged")
    refused(tmp, good[:PART + DATA_AT + 0x8000 + 100], "too early")
    refused(tmp, iso(b"SMNP01"), "another region")
    refused(tmp, iso(b"RMCE01"), "RMCE01")
    refused(tmp, bytes(0x60000), "not a Wii disc")
    refused(tmp, b"CISO" + bytes(0x60000), "Dolphin")
print("disc ok")
