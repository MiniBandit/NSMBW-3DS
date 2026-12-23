"""vault.py - the builder's half of the console lock (source/vault.h has the format).

A console is known by a code made from the name of its folder on the SD card
("Nintendo 3DS/<32 letters and digits>"). Only the code is ever kept: the name is
hashed and can't be worked back out of it.
"""
import fnmatch
import hashlib
import os
import re
import struct

from Crypto.Cipher import ChaCha20

ABC = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"
MOST = 3                                     # consoles per build
CODES, KEY = "build/consoles.txt", "build/lock.key"

# What the first course needs, from the title screen to its goal: left as it is, so that
# any console can play it (source/lockscreen.c shows what comes after).
FREE = """
spr.t3x sfx/* lv/index.txt lv/light.bin lv/lmap.bin lv/01-01-* lv/01-40-* lv/bgA_0102.t3x lv/bgA_0302.t3x lv/hill_*
music/1.mus music/2.mus music/90.mus music/91.mus music/92.mus music/93.mus music/94.mus music/95.mus music/101.mus
files/Layout/* files/US/Layout/* files/US/EngUS/Message/* files/US/SpaUS/Font/*
files/Object/Mario.arc files/Object/P_rcha.arc files/Object/bg?_0102.arc files/Object/bg?_0302.arc files/Object/switch.arc files/Object/kuribo.arc
files/Object/nokonokoA.arc files/Object/kanban_yajirushi.arc files/Object/middle_flag.arc
files/Object/obj_coin.arc files/Object/red_ring.arc files/Object/star_coin.arc files/Object/goal_set.arc files/Object/I_*
files/WorldMap/CS_W1.arc files/WorldMap/RouteInfo.arc files/WorldMap/cob*
""".split()


def is_free(name):
    return any(fnmatch.fnmatchcase(name, p) for p in FREE)


def _sha(*parts):
    return hashlib.sha256(b"".join(parts)).digest()


def _check(code):
    return ABC[_sha(code.encode())[0] & 31]


def _dashes(code):
    return "-".join(code[i:i + 4] for i in range(0, 16, 4))


def code_of(id0):
    """The code of the console whose SD card folder is called id0."""
    bits = int.from_bytes(_sha(b"NSMBW-3DS console ", id0.lower().encode()), "big") >> (256 - 75)
    code = "".join(ABC[bits >> (70 - 5 * i) & 31] for i in range(15))
    return _dashes(code + _check(code))


def read_code(text):
    """A code as somebody typed it, tidied up. None if it isn't one."""
    t = re.sub(r"[\s-]", "", text).upper().translate(str.maketrans("OIL", "011"))
    if len(t) != 16 or any(c not in ABC for c in t) or t[15] != _check(t[:15]):
        return None
    return _dashes(t)


def codes_on(root):
    """The codes of the consoles that have used the SD card at root."""
    try:
        names = os.listdir(os.path.join(root, "Nintendo 3DS"))
    except OSError:
        return []
    return [code_of(n) for n in sorted(names) if re.fullmatch(r"[0-9a-fA-F]{32}", n)]


def lock_file(key, codes):
    if not 0 < len(codes) <= MOST:
        raise ValueError(f"a build is for one to {MOST} consoles")
    rest = struct.pack("<I", len(codes)) + _sha(key, b"check")[:8]
    for code in codes:
        salt = _sha(key, b"salt", code.encode())[:16]
        mask = _sha(b"NSMBW-3DS lock", salt, code.encode())
        rest += salt + bytes(a ^ b for a, b in zip(key, mask))
    return b"NSMBWKEY" + _sha(rest)[:8] + rest


def scramble(key, name, data):
    """name and contents make the nonce, so the same file always comes out the same."""
    nonce = _sha(key, name.encode(), b"\0", _sha(data))[:8]
    return b"NSMBWLK1" + nonce + ChaCha20.new(key=key, nonce=nonce).encrypt(data)


def cards():
    """The roots of the drives that have been in a 3DS."""
    if os.name == "nt":
        places = [f"{c}:\\" for c in "DEFGHIJKLMNOPQRSTUVWXYZ"]
    else:
        tops = ["/Volumes", "/media", "/mnt", "/run/media"]
        places = [os.path.join(t, n) for t in tops if os.path.isdir(t) for n in _names(t)]
        places += [os.path.join(p, n) for p in places if not p.startswith("/Volumes") for n in _names(p)]
    return [p for p in places if codes_on(p)]


def _names(d):
    try:
        return sorted(os.listdir(d))
    except OSError:
        return []


def load_codes(root):
    try:
        with open(os.path.join(root, CODES), encoding="utf-8") as f:
            found = [read_code(x) for x in f.read().split("\n") if x.strip() and not x.startswith("#")]
    except OSError:
        return []
    return [c for c in found if c][:MOST]


def save_codes(root, codes):
    path = os.path.join(root, CODES)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write("# the consoles this folder builds for, by their codes\n" + "\n".join(codes) + "\n")


def load_key(root):
    """This folder's own key: made once, so that later builds match what is on the card."""
    path = os.path.join(root, KEY)
    try:
        with open(path, encoding="ascii") as f:
            key = bytes.fromhex(f.read().strip())
        if len(key) == 32:
            return key
    except (OSError, ValueError):
        pass
    key = os.urandom(32)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="ascii") as f:
        f.write(key.hex() + "\n")
    return key
