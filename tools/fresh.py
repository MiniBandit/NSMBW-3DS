"""Which finished steps of a build can be kept.

make goes by the files' times, and those lie: a newer builder unzipped over an old folder
has files older than what the old one made, and unzipping can give times in the future. So
each step is remembered with a fingerprint of what made it: its scripts, the modules they
import, and the disc. A step that no longer matches, or whose files are gone or empty, is
done again.
"""
import ast
import hashlib
import json
import os
import shutil
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RECORD = "build/made.json"

# step: (scripts and other files it is made from, marks that make checks, what it makes)
STEPS = {
    "levels": (["tools/mklevels.py", "tools/arealight.py", "tools/mksheets.py"], ["build/gen/lv.stamp", "build/levels.stamp"], ["build/romfs/lv", "build/gen/lv"]),
    "music": (["tools/mkmusic.py"], ["build/music.stamp"], ["build/romfs/music"]),
    "sounds": (["tools/mksfx.py", "source/audio.h"], ["build/sfx.stamp"], ["build/romfs/sfx"]),
    "effects": (["tools/mkfx.py", "tools/mkstaff.py"], ["build/fx.stamp"], ["build/romfs/film/demo.fx", "build/romfs/film/demo_fx.t3x", "build/romfs/film/staff.bin", "build/romfs/film/staff.t3x", "build/gen/demo_fx.png", "build/gen/staff.png"]),
    "sprites": (["tools/mksprites.py", "tools/mkoffs.py"], ["build/gen/spr_sheet.png"], ["build/gen/spr_sheet.png"]),
    "pictures": (["tools/discart.py"], ["build/art/icon.png"], ["build/art"]),
    "program": (["source", "Makefile", "VERSION", "tools/shbin2h.py", "cia/nsmbw3ds.rsf", "tools/titlever.py", "tools/ciafiles.py", "tools/sdcard.py", "tools/vault.py"],
                ["build/nsmbw3ds.elf"], []),
}


def imports(path):
    """The modules of tools/ a script imports."""
    with open(path, encoding="utf-8") as f:
        tree = ast.parse(f.read())
    names = set()
    for n in ast.walk(tree):
        if isinstance(n, ast.Import):
            names |= {a.name.split(".")[0] for a in n.names}
        elif isinstance(n, ast.ImportFrom) and n.module and not n.level:
            names.add(n.module.split(".")[0])
    here = os.path.dirname(path)
    return [os.path.join(here, n + ".py") for n in names if os.path.isfile(os.path.join(here, n + ".py"))]


def sources(items, root=ROOT):
    out, todo = set(), [os.path.join(root, i) for i in items]
    while todo:
        p = todo.pop()
        if os.path.isdir(p):
            todo += [os.path.join(p, n) for n in os.listdir(p) if not n.startswith(".")]
        elif p not in out and os.path.isfile(p):
            out.add(p)
            if p.endswith(".py"):
                todo += imports(p)
    return sorted(out)


def fingerprint(items, extra="", root=ROOT):
    h = hashlib.sha256(extra.encode())
    for p in sources(items, root):
        with open(p, "rb") as f:             # line endings differ between systems
            h.update(os.path.relpath(p, root).replace(os.sep, "/").encode() + b"\0" + f.read().replace(b"\r\n", b"\n"))
    return h.hexdigest()[:24]


def filled(path):
    """A file with something in it, or a folder that has one."""
    if os.path.isdir(path):
        return any(filled(os.path.join(path, n)) for n in os.listdir(path))
    return os.path.isfile(path) and os.path.getsize(path) > 0


def fingerprints(extra="", program="", root=ROOT):
    return {s: fingerprint(items, program if s == "program" else extra, root) for s, (items, _, _) in STEPS.items()}


def read(root=ROOT):
    try:
        with open(os.path.join(root, RECORD), encoding="utf-8") as f:
            r = json.load(f)
        return r if isinstance(r, dict) else {}
    except (OSError, ValueError):
        return {}


def prepare(now, root=ROOT):
    """Before make: forget the steps that must be done again. Returns their names."""
    t, was, again = time.time(), read(root), []
    for top in ("source", "tools", "cia", "extracted"):       # no times in the future
        for d, _, names in os.walk(os.path.join(root, top)):
            for p in (os.path.join(d, n) for n in names):
                if os.path.getmtime(p) > t:
                    os.utime(p, (t, t))
    for step, (_, marks, made) in STEPS.items():
        marks = [os.path.join(root, m) for m in marks]
        have = all(os.path.exists(m) for m in marks) and all(filled(os.path.join(root, m)) for m in made)
        if have and was.get(step) == now[step]:
            for m in marks[:0 if step == "program" else None]:
                os.utime(m)                  # make must not think otherwise
            continue
        if any(os.path.exists(m) for m in marks):
            again.append(step)
        for m in marks:
            if os.path.exists(m):
                os.remove(m)
        for m in made:                       # what is left may be half written, or from older tools
            if os.path.isdir(os.path.join(root, m)):
                shutil.rmtree(os.path.join(root, m))
        if step == "program" and os.path.isdir(os.path.join(root, "build")):
            for n in os.listdir(os.path.join(root, "build")):
                if n.endswith((".o", ".elf", ".cia")):
                    os.remove(os.path.join(root, "build", n))
    return again


def finished(now, root=ROOT):
    """After make, also one that failed: remember the steps it got through. Returns the
    steps that say they are done but made nothing."""
    empty, done = [], {}
    for step, (_, marks, made) in STEPS.items():
        if all(os.path.exists(os.path.join(root, m)) for m in marks):
            if all(filled(os.path.join(root, m)) for m in made):
                done[step] = now[step]
            else:
                empty.append(step)
    to = os.path.join(root, RECORD)
    os.makedirs(os.path.dirname(to), exist_ok=True)
    with open(to + ".part", "w", encoding="utf-8") as f:
        json.dump(done, f, indent=1)
    os.replace(to + ".part", to)
    return empty
