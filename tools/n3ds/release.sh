#!/bin/bash
# The whole New 3DS build as it is released: release.sh [OUTDIR] (build/3ds).  After tools/n3ds/prepare.py.  Needs Docker, and about 4 GB of memory for it.
# With MAKEROM and BANNERTOOL set (package.sh), it also packs kh1-3ds.cia.
set -euo pipefail
full() { case $1 in /*) echo "$1";; *) echo "$PWD/$1";; esac; }
out=${1:+$(full "$1")}
for t in MAKEROM BANNERTOOL; do
  [ -n "${!t:-}" ] || continue
  printf -v "$t" %s "$(full "${!t}")"; export "$t"
  [ -x "${!t}" ] || { echo "$t: ${!t} is not a program that can be run"; exit 1; }
done
cd "$(dirname "$0")/../.."
[ -f out/overlays/wm.x ] && [ -f decomp/SLPS_251.98 ] || { echo "first: python3 -I tools/n3ds/prepare.py /path/to/your/kh1.iso"; exit 1; }
# (the image by its number: tools/n3ds/counts belong to its compiler)
export DEVKITARM_IMAGE=${DEVKITARM_IMAGE:-devkitpro/devkitarm@sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5}
docker run --rm --network none -v "$PWD:/w" -w /w "$DEVKITARM_IMAGE" bash -lc '
  set -e
  python3 -I tools/n3ds/build.py
  python3 -I tools/n3ds/profiled.py use tools/n3ds/counts
  python3 -I tools/vita/nodata_check.py out/n3ds/kh1-arm SLPS_251.98 --also LIBSSL.IRX out/overlays/*.x --nm $DEVKITARM/bin/arm-none-eabi-nm'
if [ -n "${MAKEROM:-}" ] && [ -n "${BANNERTOOL:-}" ]; then bash tools/n3ds/package.sh "${out:-build/3ds}"
else echo "built: out/n3ds/kh1-arm (set MAKEROM and BANNERTOOL to pack a CIA)"; fi
