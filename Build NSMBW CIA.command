#!/bin/bash
# macOS: double-click, then drag your New Super Mario Bros. Wii (USA) disc image into the window.
# Linux: run  bash "Build NSMBW CIA.command"  and type or paste the path.
set -o pipefail
cd "$(dirname "$0")" || exit 1
fits='import sys; sys.exit(not (3, 10) <= sys.version_info[:2] < (3, 16))'
PYTHON=
for c in python3 python3.15 python3.14 python3.13 python3.12 python3.11 python3.10; do
	command -v "$c" >/dev/null 2>&1 && "$c" -c "$fits" 2>/dev/null && { PYTHON=$c; break; }
done
[ -n "$PYTHON" ] || { echo "Python 3.10 to 3.15 is needed: https://www.python.org/downloads/"; exit 1; }
disc=
if [ -d extracted/files/Stage ] && [ ! -e extracted/unfinished ]; then
	echo "Your disc is already unpacked, so no image is needed."
else
	# read without -r undoes the backslashes Terminal adds to a dragged path
	read -p "Drag your New Super Mario Bros. Wii (USA) disc image here and press Return: " disc
	disc="${disc%\"}"; disc="${disc#\"}"; disc="${disc%\'}"; disc="${disc#\'}"
	[ -f "$disc" ] || { echo "No disc image at: $disc"; exit 1; }
fi
[ -x .venv/bin/python ] || "$PYTHON" -m venv .venv || exit 1
.venv/bin/python -c 'import numpy, PIL, Crypto' 2>/dev/null || .venv/bin/python -m pip install -r requirements.txt || exit 1
PYTHONUNBUFFERED=1 .venv/bin/python tools/build_cia.py ${disc:+"$disc"} 2>&1 | tee build-log.txt
status=$?
[ $status -eq 0 ] || echo "The build failed. build-log.txt has the details."
exit $status
