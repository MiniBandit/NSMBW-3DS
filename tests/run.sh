#!/bin/bash
# Host-side unit tests (no 3DS toolchain needed): layout core now, more as they land.
set -e
cd "$(dirname "$0")/.."
OUT=${TMPDIR:-/tmp}/nsmbw3ds-tests
mkdir -p "$OUT"
python3 tests/make_lyt_samples.py "$OUT/lyt"
gcc -Wall -Wextra -O1 -g -fsanitize=address,undefined -o "$OUT/lyt_test" tests/lyt_test.c source/lytcore.c -lm
"$OUT/lyt_test" "$OUT/lyt"
