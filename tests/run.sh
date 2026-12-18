#!/bin/bash
# Host-side unit tests (no 3DS toolchain needed): layout core now, more as they land.
set -e
cd "$(dirname "$0")/.."
OUT=${TMPDIR:-/tmp}/nsmbw3ds-tests
mkdir -p "$OUT"
python3 tests/make_lyt_samples.py "$OUT/lyt"
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/lyt_test" tests/lyt_test.c source/lytcore.c -lm
"$OUT/lyt_test" "$OUT/lyt"

# BRRES: the C reader against tools/brres.py on a synthetic model
python3 tests/make_brres_sample.py "$OUT/sample.brres"
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/brres_test" tests/brres_test.c source/brres.c source/gxtex.c -lm
"$OUT/brres_test" "$OUT/sample.brres" > "$OUT/brres_c.txt"
python3 tests/brres_ref.py "$OUT/sample.brres" > "$OUT/brres_py.txt"
python3 - "$OUT/brres_c.txt" "$OUT/brres_py.txt" <<'PY'
import sys
a = open(sys.argv[1]).read().split("\n")
b = open(sys.argv[2]).read().split("\n")
assert len(a) == len(b), f"line count {len(a)} vs {len(b)}"
for i, (x, y) in enumerate(zip(a, b)):
    if x == y:
        continue
    xs, ys = x.split(), y.split()
    assert len(xs) == len(ys), f"line {i+1}: {x!r} vs {y!r}"
    for p, q in zip(xs, ys):
        try:
            assert abs(float(p) - float(q)) < 2e-3, f"line {i+1}: {x!r} vs {y!r}"
        except ValueError:
            assert p == q, f"line {i+1}: {x!r} vs {y!r}"
print("brres: C matches tools/brres.py on", len(a), "lines")
PY
"$OUT/brres_test" "$OUT/sample.brres" truncate

# World map graph: layout order, unlocking and walking
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/worldmap_test" tests/worldmap_test.c source/worldmap.c -lm
"$OUT/worldmap_test"

# World map graph from the game's RouteInfo CSVs: roads, forks, unlocking
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/wmgraph_test" tests/wmgraph_test.c source/wmgraph.c
"$OUT/wmgraph_test"


# Sound sequencer: commands, timing, tracks and rendering on a synthetic instrument
python3 tests/rseq_test.py

# sprites.cfg parsing
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/excfg_test" tests/excfg_test.c source/excfg.c
"$OUT/excfg_test"

# touch buttons / minimap
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/uicore_test" tests/uicore_test.c source/uicore.c
"$OUT/uicore_test"
python3 tests/findmodels_test.py "$OUT/sample.brres"
