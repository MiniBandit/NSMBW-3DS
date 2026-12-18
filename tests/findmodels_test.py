#!/usr/bin/env python3
"""Builds a fake Object/ directory from the synthetic brres and checks tools/findmodels.py."""
import os, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sample = open(sys.argv[1], "rb").read()


def u8_arc(files):
    names = b"\0"
    offs = []
    for n, _ in files:
        offs.append(len(names))
        names += n.encode() + b"\0"
    count = 1 + len(files)
    root_off = 0x20
    header_size = count * 12 + len(names)
    data_off = (root_off + header_size + 0x3F) & ~0x3F
    nodes = struct.pack(">HHII", 0x0100, 0, 0, count)
    pos = data_off
    blobs = b""
    for (n, d), o in zip(files, offs):
        nodes += struct.pack(">HHII", 0, o, pos, len(d))
        pad = (len(d) + 0x1F) & ~0x1F
        blobs += d + b"\0" * (pad - len(d))
        pos += pad
    head = struct.pack(">4I", 0x55AA382D, root_off, header_size, data_off) + b"\0" * 16
    body = head + nodes + names
    body += b"\0" * (data_off - len(body))
    return body + blobs


with tempfile.TemporaryDirectory() as d:
    obj = os.path.join(d, "Object")
    os.mkdir(obj)
    for n in ("nokonokoA", "nokonokoB", "I_kinoko", "met", "togezo", "karon", "kameck", "unrelated"):
        open(os.path.join(obj, n + ".arc"), "wb").write(u8_arc([(n + ".brres", sample)]))
    cfg = os.path.join(d, "models.cfg")
    out = subprocess.run([sys.executable, os.path.join(ROOT, "tools/findmodels.py"), "--objects", obj,
                          "--models-cfg", cfg, "--bosses", "--list"], capture_output=True, text=True)
    assert out.returncode == 0, out.stderr
    text = open(cfg).read()
    assert "koopa nokonokoA nokonokoA.brres M" in text, text
    assert "buzzy met met.brres M" in text, text
    assert "spiny togezo" in text and "drybones karon" in text, text
    assert "# <sprite id> kamek kameck kameck.brres M" in out.stdout, out.stdout
    assert "unrelated: unrelated.brres models=M anims=A" in out.stdout, out.stdout
    assert "# gear: no matching archive" in out.stdout
print("findmodels ok")
