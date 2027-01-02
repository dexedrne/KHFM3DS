#!/bin/bash
# Apple Silicon, Xcode, Homebrew CMake and Ninja, Python 3.12+, mymcplus.
set -euo pipefail
umask 077
project=$(cd "$(dirname "$0")/.." && pwd)
if [[ ${1:-} != --check ]]; then
    test -f "$project/decomp/layout.tsv" || { echo "Initialize the decomp submodule first." >&2; exit 1; }
    iso=$(realpath "${1:?Pass the path to your ISO or --check}")
    if [[ -n ${KHSMC_COAT:-} ]]; then coat=$(realpath "$KHSMC_COAT"); fi
    if [[ -n ${KHSMC_VU1:-} ]]; then profiles=$(realpath "$KHSMC_VU1"); fi
    out=$PWD/KHSMC.ipa
    test -f "$iso" && test ! -e "$out" || { echo "Check the input ISO and choose a folder without KHSMC.ipa." >&2; exit 1; }
fi
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
cd "$work"
ln -s "$project" kh
mkdir ps
revision=15086028ae00be887ad966aa75e7035f95d77bc7
curl -fsSL "https://codeload.github.com/royilkom-alt/PS2Apple/tar.gz/$revision" | tar xz -C ps --strip-components=1
export PYTHONPATH="$PWD/ps/Backend/ports/generic:$PWD/ps/Backend:$PWD/kh/iphone"
export PYTHONDONTWRITEBYTECODE=1
bash kh/iphone/icons.sh
if [[ $1 == --check ]]; then
    clang++ -std=c++20 -Wall -Wextra -Werror -Ikh/host/ovr kh/iphone/test.cpp -o test
    ./test
    python3 - <<'PYTHON'
from pathlib import Path
import launcher, duo, action
backend = Path("ps/Backend")
launcher.configure(backend)
duo.apply(backend)
action.interface(Path("kh"),backend)
PYTHON
    mkdir sdl
    sdl=$(python3 -c 'from ios_deps import SDL_REV; print(SDL_REV)')
    curl -fsSL "https://codeload.github.com/libsdl-org/SDL/tar.gz/$sdl" | tar xz -C sdl --strip-components=1
    cd ps/Backend
    flags=(-target arm64-apple-ios18.0 -fobjc-arc -fblocks -I../../sdl/include -Iios -Iengine/runtime/include -Iengine/host)
    xcrun --sdk iphoneos clang "${flags[@]}" -c ios/PS2Launcher.m ios/PS2Touch.m ios/PS2DiscPicker.m
    xcrun --sdk iphoneos clang++ "${flags[@]}" -std=c++20 -c ports/generic/ios/main.mm
    exit
fi
ln -s "$iso" kh1.iso
if [[ -n ${profiles:-} ]]; then
    mkdir -p stage/vu1
    cp "$profiles"/*.bin stage/vu1/
fi
if [[ -n ${coat:-} ]]; then
    python3 kh/tools/action/coat.py kh1.iso "$coat" Coat.bin
fi
mymcplus blank.ps2 format
python3 - <<'PY'
from pathlib import Path
import build, translate, launcher, duo, action, bundle
root = Path.cwd()
backend = root/'ps/Backend'
stage = root/'stage'
stage.mkdir(exist_ok=True)
build.JOBS = 2
deps = build.prepare(root/'cache',desktop_metal=True)
generated = translate.translate(root/'kh',root/'kh1.iso',stage,deps)
game = build.GameplayProbe((),tuple(f'{i}:circle:12' for i in range(320,14001,135))+
                           tuple(f'{i}:start:8' for i in range(2510,11800,420)),
                           ('10500:ly:0:220','12300:lx:255:240'),metal=True)
probe = deps.make_probe(stage/'host',generated,game)
result = build.probe(probe, root/'kh1.iso',stage,(700,1800,3200,6200,9000,11000,14000),
                     check_windows=True,gameplay=game)
if not result.complete or not result.moving_video:
    raise RuntimeError(result.detail)
build.run([deps.host_tool('vurecomp'),stage/'vu1',generated,'--vu0-dir',stage/'vu0'])
launcher.configure(backend)
duo.apply(backend)
action.install(root/'kh',generated,backend)
exe = build.compile_ios(deps,generated,stage/'iPhoneOS')
bundle.bundle(root,deps,exe)
PY
cp -n KHSMC/KHSMC.ipa "$out"
