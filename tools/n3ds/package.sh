#!/bin/bash
# Packs out/n3ds/kh1-arm as a CIA and a CCI: package.sh OUTDIR.  Needs what host/n3ds/testapp/build.sh needs.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); out=$(mkdir -p "$1" && cd "$1" && pwd)
cp "$root/host/n3ds/art/icon.png" "$out/"
# Use the port artwork with a silent HOME menu banner.
python3 - "$root/host/n3ds/art/banner.bnr" "$out/banner.bnr" <<'PYTHON'
from pathlib import Path
import struct, sys
data = Path(sys.argv[1]).read_bytes()
sound, = struct.unpack_from("<I", data, 132)
if data[:4] != b"CBMD" or sound < 136 or data[sound:sound+4] != b"CWAV":
    raise SystemExit("Unexpected banner layout")
Path(sys.argv[2]).write_bytes(data[:132] + bytes(4) + data[136:sound])
PYTHON
docker run --rm -v "$root/out/n3ds/kh1-arm:/in.elf:ro" -v "$out:/out" "${DEVKITARM_IMAGE:-devkitpro/devkitarm:latest}" bash -lc '$DEVKITARM/bin/arm-none-eabi-strip -o /out/kh1.elf /in.elf'
docker run --rm --platform linux/amd64 -v "$out:/out" -v "$BANNERTOOL:/b/bannertool:ro" debian:trixie-slim bash -c '
  set -e; /b/bannertool makesmdh -s "KHFM Action" -l "KHFM Action" -p "KH1 3DS project" -i /out/icon.png -f visible,nosavebackups,new3ds -o /out/icon.icn' > /dev/null
for f in cia cci; do "$MAKEROM" -f $f -o "$out/kh1-3ds.$f" -elf "$out/kh1.elf" -rsf "$root/host/n3ds/app.rsf" -icon "$out/icon.icn" -banner "$out/banner.bnr" -exefslogo -target t; done
ls -la "$out"/kh1-3ds.c??
