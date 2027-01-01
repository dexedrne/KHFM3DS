#!/bin/bash
# Builds the test app: build.sh OUTDIR.  Needs Docker (devkitpro/devkitarm, debian:trixie-slim), and MAKEROM and BANNERTOOL set to the
# two tools (makerom for this computer, bannertool for x86-64 Linux).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); out=$(mkdir -p "$1" && cd "$1" && pwd)
python3 -I "$here/art.py" "$out"
docker run --rm -v "$here:/src:ro" -v "$out:/out" devkitpro/devkitarm:latest bash -lc '
  set -e; A="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
  $DEVKITARM/bin/arm-none-eabi-gcc $A -std=gnu11 -O2 -g -Wall -Wextra -Werror -D__3DS__ -I$DEVKITPRO/libctru/include /src/main.c -specs=3dsx.specs -L$DEVKITPRO/libctru/lib -lctru -lm -o /out/app.elf'
docker run --rm --platform linux/amd64 -v "$out:/out" -v "$(dirname "$BANNERTOOL"):/b:ro" debian:trixie-slim bash -c '
  set -e; /b/bannertool makesmdh -s "KH1 3DS test" -l "KH1 3DS test: memory, buttons, disc" -p "KH1 3DS project" -i /out/icon.png -f visible,nosavebackups,new3ds -o /out/icon.icn
  /b/bannertool makebanner -i /out/banner.png -a /out/sound.wav -o /out/banner.bnr'
for f in cia cci; do "$MAKEROM" -f $f -o "$out/kh1-3ds-test.$f" -elf "$out/app.elf" -rsf "$here/app.rsf" -icon "$out/icon.icn" -banner "$out/banner.bnr" -exefslogo -target t; done
ls -la "$out"/kh1-3ds-test.*
