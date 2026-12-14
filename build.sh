#!/bin/bash
# Convenience wrapper: build the .3dsx and print where it landed.
set -euo pipefail
cd "$(dirname "$0")"
make "$@"
echo
echo "built: build/nsmbw3ds.3dsx"