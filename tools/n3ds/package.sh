#!/bin/bash
# Packs out/n3ds/kh1-arm as a CIA and a CCI: package.sh OUTDIR.  Needs what host/n3ds/testapp/build.sh needs.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); out=$(mkdir -p "$1" && cd "$1" && pwd)
cp "$root/host/n3ds/art/icon.png" "$root/host/n3ds/art/banner.bnr" "$out/" # (the banner: a moving one, made ready, with its sound)
docker run --rm -v "$root/out/n3ds/kh1-arm:/in.elf:ro" -v "$out:/out" "${DEVKITARM_IMAGE:-devkitpro/devkitarm:latest}" bash -lc '$DEVKITARM/bin/arm-none-eabi-strip -o /out/kh1.elf /in.elf'
docker run --rm --platform linux/amd64 -v "$out:/out" -v "$BANNERTOOL:/b/bannertool:ro" debian:trixie-slim bash -c '
  set -e; /b/bannertool makesmdh -s "Kingdom Hearts Final Mix 3D" -l "Kingdom Hearts Final Mix 3D" -p "KH1 3DS project" -i /out/icon.png -f visible,nosavebackups,new3ds -o /out/icon.icn' > /dev/null
for f in cia cci; do "$MAKEROM" -f $f -o "$out/kh1-3ds.$f" -elf "$out/kh1.elf" -rsf "$root/host/n3ds/app.rsf" -icon "$out/icon.icn" -banner "$out/banner.bnr" -exefslogo -target t; done
ls -la "$out"/kh1-3ds.c??
