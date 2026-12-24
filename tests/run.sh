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
            tol = 0.03 if xs[0] == "n" else 2e-3   # normals are stored in bytes
            assert abs(float(p) - float(q)) < tol, f"line {i+1}: {x!r} vs {y!r}"
        except ValueError:
            assert p == q, f"line {i+1}: {x!r} vs {y!r}"
print("brres: C matches tools/brres.py on", len(a), "lines")
PY
"$OUT/brres_test" "$OUT/sample.brres" truncate
gcc -Wall -Wextra -Wno-unused-function -O1 -g -fsanitize=address,undefined -o "$OUT/oom_test" tests/oom_test.c source/gxtex.c -lm
"$OUT/oom_test" "$OUT/sample.brres"
gcc -Wall -Wextra -Wno-unused-function -O1 -g -fsanitize=address,undefined -o "$OUT/material_test" tests/material_test.c source/gxtex.c -lm
"$OUT/material_test"

# The game's message text (BMG)
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/msgtext_test" tests/msgtext_test.c source/msgtext.c
"$OUT/msgtext_test"

# World map graph from the game's RouteInfo CSVs: roads, forks, unlocking
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/wmgraph_test" tests/wmgraph_test.c source/wmgraph.c
"$OUT/wmgraph_test"


# Sound sequencer: commands, timing, tracks and rendering on a synthetic instrument
python3 tests/rseq_test.py

# sprites.cfg parsing
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/unpack_test" tests/unpack_test.c source/unpack.c
rm -rf "$OUT/unpack" && mkdir -p "$OUT/unpack"
"$OUT/unpack_test" "$OUT/unpack"
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/excfg_test" tests/excfg_test.c source/excfg.c
"$OUT/excfg_test"

# the disc reader: made-up ISO, WBFS, RVZ and NKit images
python3 tests/disc_test.py
python3 tests/builder_test.py
python3 tests/titlever_test.py
python3 tests/checkupdate_test.py
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/homeart_test" tests/homeart_test.c source/homeart.c source/vault.c -lm
python3 tests/homeart_test.py "$OUT/homeart_test" "$OUT"

# the console lock: the 3DS's half against the builder's
rm -rf "$OUT/vault" && python3 tests/vault_test.py "$OUT/vault"
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/vault_test" tests/vault_test.c source/vault.c
"$OUT/vault_test" "$OUT/vault"

# the story scenes' cues
gcc -Wall -Wextra -Wno-missing-field-initializers -O1 -g -fsanitize=address,undefined -o "$OUT/filmcue_test" tests/filmcue_test.c source/filmcue.c -lm
"$OUT/filmcue_test"

# the player's movement, against the numbers in the game's program
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -Itests/stub -o "$OUT/player_test" tests/player_test.c source/player.c -lm
"$OUT/player_test"

# switches, turning and sliding lifts, the scrolling camera
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -Itests/stub -o "$OUT/gimmick_test" tests/gimmick_test.c source/gimmick.c source/lifts.c source/rail.c source/player.c -lm
"$OUT/gimmick_test"
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -Itests/stub -o "$OUT/rail_test" tests/rail_test.c source/rail.c -lm
"$OUT/rail_test"
gcc -Wall -Wextra -Wno-missing-field-initializers -O1 -g -fsanitize=address,undefined -Itests/stub -Isource -o "$OUT/carry_test" tests/carry_test.c source/enemies.c source/player.c -lm
"$OUT/carry_test"
gcc -Wall -Wextra -Wno-missing-field-initializers -O1 -g -fsanitize=address,undefined -Itests/stub -Isource -o "$OUT/cog_test" tests/cog_test.c source/player.c -lm
"$OUT/cog_test"
gcc -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -O1 -g -fsanitize=address,undefined -Itests/stub -Isource -o "$OUT/house_test" tests/house_test.c source/house.c -lm
"$OUT/house_test"
gcc -Wall -Wextra -Wno-missing-field-initializers -O1 -g -fsanitize=address,undefined -Itests/stub -Isource -o "$OUT/critter_test" tests/critter_test.c source/critters.c source/beasts.c source/enemies.c source/gimmick.c source/lifts.c source/rail.c source/player.c -lm
"$OUT/critter_test"
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -Itests/stub -o "$OUT/backdrop_test" tests/backdrop_test.c source/backdrop.c -lm
"$OUT/backdrop_test"
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -Itests/stub -o "$OUT/playeranim_test" tests/playeranim_test.c source/playeranim.c -lm
"$OUT/playeranim_test"

# the hole in a false wall
gcc -Wall -Wextra -Wno-missing-field-initializers -O1 -g -fsanitize=address,undefined -Itests/stub -Isource -o "$OUT/falsewall_test" tests/falsewall_test.c source/falsewall.c -lm
"$OUT/falsewall_test"

# saves of earlier versions, and of a console whose power went
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -Itests/stub -o "$OUT/save_test" tests/save_test.c source/save.c
(cd "$OUT" && ./save_test)

# touch buttons / minimap
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/uicore_test" tests/uicore_test.c source/uicore.c
"$OUT/uicore_test"
python3 tests/findmodels_test.py "$OUT/sample.brres"

# Zone backgrounds and their scroll rates; copying the game files to an SD card
python3 tests/course_test.py
