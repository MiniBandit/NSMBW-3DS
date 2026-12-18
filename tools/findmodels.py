#!/usr/bin/env python3
"""
findmodels.py - find the game's enemy models in your own extracted disc dump
and write the SD-card config the 3DS build reads, so the 3D enemies use the
right archives without guessing names.

    python3 tools/findmodels.py [--objects extracted/files/Object]
                                [--list] [--models-cfg models.cfg]
                                [--bosses]

--list        every Object/*.arc with its models and animations
--models-cfg  write models.cfg for Koopa, Buzzy Beetle, Spiny and Dry Bones
              (copy it to sdmc:/3ds/nsmbw-3ds/models.cfg)
--bosses      print candidate archives for Kamek, Bowser Jr., Bowser and the
              gears, as commented sprites.cfg lines (the sprite ids come from
              unhandled.txt on the SD card, see docs/STATUS.md)

Nothing from the game is stored in this repository; this only reads your dump.
"""

import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from u8 import read_archive          # noqa: E402
from brres import Brres              # noqa: E402

ENEMIES = {
    # kind: (preferred exact names, loose keyword pattern)
    "koopa": (["nokonokoa", "nokonoko"], r"^noko|koopa_?troopa"),
    "buzzy": (["met", "metto"], r"^met|buzzy"),
    "spiny": (["togezo", "togezo_met"], r"togezo|spiny"),
    "drybones": (["karon", "karon_bone"], r"karon|dry_?bones"),
}
BOSSES = {
    "kamek": r"kame[ck]|magikoopa",
    "bowserjr": r"koopa_?jr|junior|clown",
    "bowser": r"^(boss)?koopa$|bowser|daimaou",
    "gear": r"gear|haguruma|rotation_?gear",
}
ANIMS = ["walk", "walkA", "run", "move", "wait"]


def scan(objdir):
    """-> {arcname: [(brres file, [models], [anims])]}"""
    out = {}
    for fn in sorted(os.listdir(objdir)):
        if not fn.lower().endswith(".arc"):
            continue
        name = fn[:-4]
        try:
            arc, blob = read_archive(os.path.join(objdir, fn))
        except Exception:
            continue
        entries = []
        for f, off, size in arc.files():
            if not f.lower().endswith(".brres"):
                continue
            try:
                b = Brres(blob[off:off + size])
            except Exception:
                continue
            models = list(b.groups.get("3DModels(NW4R)", {}))
            anims = list(b.groups.get("AnmChr(NW4R)", {}))
            entries.append((f, models, anims))
        if entries:
            out[name] = entries
    return out


def pick(name, entries):
    """(brres file, model, anim) for an archive."""
    ent = next((e for e in entries if e[0][:-6].lower() == name.lower()), entries[0])
    f, models, anims = ent
    model = next((m for m in models if m.lower() == name.lower()), models[0] if models else "")
    anim = ""
    for want in ANIMS:
        a = next((x for x in anims if x.lower() == want.lower()), None)
        if a:
            anim = a
            break
    return f, model, anim


def find(arcs, exact, loose):
    for n in exact:
        for a in arcs:
            if a.lower() == n:
                return a
    cands = [a for a in arcs if re.search(loose, a, re.I)]
    cands.sort(key=lambda s: (len(s), s))
    return cands[0] if cands else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--objects", default="extracted/files/Object")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--models-cfg")
    ap.add_argument("--bosses", action="store_true")
    a = ap.parse_args()
    if not os.path.isdir(a.objects):
        sys.exit(f"{a.objects}: not a directory (extract your disc first, see README)")
    arcs = scan(a.objects)
    if a.list:
        for n, ents in arcs.items():
            for f, models, anims in ents:
                print(f"{n}: {f} models={','.join(models) or '-'} anims={','.join(anims) or '-'}")
    if a.models_cfg:
        lines = ["# written by tools/findmodels.py"]
        for kind, (exact, loose) in ENEMIES.items():
            n = find(arcs, exact, loose)
            if not n:
                lines.append(f"# {kind}: no matching archive found")
                continue
            f, model, anim = pick(n, arcs[n])
            lines.append(f"{kind} {n} {f} {model}" + (f" {anim}" if anim else ""))
        with open(a.models_cfg, "w") as fh:
            fh.write("\n".join(lines) + "\n")
        print("\n".join(lines))
    if a.bosses:
        for kind, pat in BOSSES.items():
            hits = [n for n in arcs if re.search(pat, n, re.I)]
            if not hits:
                print(f"# {kind}: no matching archive")
            for n in hits[:6]:
                f, model, anim = pick(n, arcs[n])
                print(f"# <sprite id> {kind} {n} {f} {model}" + (f" {anim}" if anim else ""))


if __name__ == "__main__":
    main()
