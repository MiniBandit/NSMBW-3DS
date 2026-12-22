#!/usr/bin/env python3
"""Reference dump from tools/brres.py for the synthetic sample, in the same
text format as tests/brres_test.c, to diff the two."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import brres as B  # noqa: E402

FRAMES = [0.0, 0.5, 3.0, 7.25, 12.0, 19.0, 20.0]

d = Path(sys.argv[1]).read_bytes()
br = B.Brres(d)
m = B.Model(br, "M")
a = B.Chr0(br, "A")
for f in [None] + FRAMES:
    W = m.world_mats(a.local(m, f) if f is not None else None)
    tris = list(m.triangles(W, normals=True))
    print(f"frame {'bind' if f is None else f} tris {len(tris)}")
    for mname, verts, xlu in tris:
        print("mat", mname, int(xlu))
        for pos, uv, n in verts:
            print("%.4f %.4f %.4f %.4f %.4f" % (pos[0], pos[1], pos[2], uv[0], uv[1]))
            print("n %.3f %.3f %.3f" % tuple(n))
