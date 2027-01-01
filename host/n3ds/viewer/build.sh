#!/bin/bash
# Builds the graphics test: build.sh OUTDIR.  Needs what ../testapp/build.sh needs.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); out=$(mkdir -p "$1" && cd "$1" && pwd)
python3 -I "$here/../testapp/art.py" "$out"
docker run --rm -v "$here/../../..:/w:ro" -v "$out:/out" devkitpro/devkitarm:latest bash -lc '
  set -e; cd /w; python3 -I tools/n3ds/shader.py /tmp/gpu_shbin.h
  $DEVKITARM/bin/arm-none-eabi-gcc -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -std=gnu11 -O2 -g -Wall -Wextra -Werror -D__3DS__ -DVERT_MAX=100000u -I/tmp \
    -I$DEVKITPRO/libctru/include host/n3ds/viewer/main.c host/n3ds/gpu.c -specs=3dsx.specs -L$DEVKITPRO/libctru/lib -lcitro3d -lctru -lm -o /out/app.elf'
docker run --rm --platform linux/amd64 -v "$out:/out" -v "$(dirname "$BANNERTOOL"):/b:ro" debian:trixie-slim bash -c '
  set -e; /b/bannertool makesmdh -s "KH1 3DS graphics" -l "KH1 3DS: graphics test" -p "KH1 3DS project" -i /out/icon.png -f visible,nosavebackups,new3ds -o /out/icon.icn
  /b/bannertool makebanner -i /out/banner.png -a /out/sound.wav -o /out/banner.bnr' > /dev/null
for f in cia cci; do "$MAKEROM" -f $f -o "$out/kh1-3ds-graphics.$f" -elf "$out/app.elf" -rsf "$here/app.rsf" -icon "$out/icon.icn" -banner "$out/banner.bnr" -exefslogo -target t; done
ls -la "$out"/kh1-3ds-graphics.*
