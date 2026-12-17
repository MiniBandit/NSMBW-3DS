#!/bin/bash
# Build the .3dsx. Output and errors also go to build/build.log.
cd "$(dirname "$0")"
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITARM=${DEVKITARM:-$DEVKITPRO/devkitARM}
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"
for t in arm-none-eabi-gcc tex3ds 3dsxtool; do
  command -v $t >/dev/null || { echo "missing: $t (is devkitPro 3ds-dev installed?)"; exit 1; }
done
python3 -c 'import numpy, PIL' 2>/dev/null || pip3 install numpy pillow
mkdir -p build
make -j8 "$@" 2>&1 | tee build/build.log
st=${PIPESTATUS[0]}
echo
if [ $st -eq 0 ]; then echo "built: build/nsmbw3ds.3dsx"; else echo "BUILD FAILED - see build/build.log"; fi
exit $st
