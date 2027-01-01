#!/usr/bin/env python3
"""Gets a fresh clone ready for tools/n3ds/build.py, from your own disc image.

    python3 -I tools/n3ds/prepare.py /path/to/your/kh1.iso

It fetches the decompilation (the decomp/ submodule), applies patches/decomp-3ds.patch to it, and takes from the disc image the files the build
translates or measures: SLPS_251.98, LIBSSL.IRX and the overlays.  They stay on this computer (.gitignore names them all); the program that is built
holds none of their bytes (tools/vita/nodata_check.py).  Needs Python 3.11 or later, git and make.  It can be run again at any time."""
import shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DECOMP, PATCH = ROOT / "decomp", ROOT / "patches" / "decomp-3ds.patch"


def run(*command, cwd=ROOT, quiet=False):
    r = subprocess.run([str(c) for c in command], cwd=cwd, capture_output=quiet, text=True)
    return r.returncode == 0


def must(what, *command, cwd=ROOT):
    if not run(*command, cwd=cwd):
        sys.exit("prepare: %s failed" % what)


if sys.version_info < (3, 11):
    sys.exit("prepare: Python 3.11 or later is needed, this is %d.%d" % sys.version_info[:2])
if len(sys.argv) != 2 or not Path(sys.argv[1]).is_file():
    sys.exit("usage: python3 -I tools/n3ds/prepare.py /path/to/your/kh1.iso")
iso = Path(sys.argv[1]).resolve()

AGAIN = "git submodule update --init --force decomp"
out = lambda *c: subprocess.run([str(x) for x in c], cwd=ROOT, capture_output=True, text=True).stdout.strip()
if not (DECOMP / "Makefile").exists():
    must("fetching decomp/", "git", "submodule", "update", "--init", "decomp")
if out("git", "-C", DECOMP, "rev-parse", "HEAD") != out("git", "rev-parse", "HEAD:decomp"):
    sys.exit("prepare: decomp/ is not at the commit this version needs. Run: %s\nand then this again (changes of your own in decomp/ are lost by it)" % AGAIN)
if run("git", "apply", "--check", PATCH, cwd=DECOMP, quiet=True):
    must("patches/decomp-3ds.patch", "git", "apply", PATCH, cwd=DECOMP)
    print("prepare: decomp/ patched for the 3DS")
elif run("git", "apply", "--check", "-R", PATCH, cwd=DECOMP, quiet=True):
    print("prepare: decomp/ has the 3DS patch already")
else:
    sys.exit("prepare: patches/decomp-3ds.patch fits decomp/ neither way. Run: %s\nand then this again (changes of your own in decomp/ are lost by it)" % AGAIN)

DISC = ROOT / "patches" / "decomp-v2001.patch"
if run("git", "apply", "--check", DISC, cwd=DECOMP, quiet=True):
    must(DISC.name, "git", "apply", DISC, cwd=DECOMP)
elif not run("git", "apply", "--check", "-R", DISC, cwd=DECOMP, quiet=True):
    sys.exit("prepare: cannot apply " + DISC.name)

sys.path.insert(0, str(ROOT / "tools" / "shift"))
from extract_kingdom import Image  # noqa: E402

try:
    image = Image(iso)
    entries = image.root_files()
except Exception:
    entries = {}
if not {"SLPS_251.98", "LIBSSL.IRX"} <= set(entries):
    sys.exit("prepare: %s is not an image of Kingdom Hearts Final Mix (SLPS-25198)" % iso.name)
if not run(sys.executable, "-I", "tools/vita/discmap.py", "--check", iso):
    sys.exit("prepare: this version of the disc is not known. Known are:\n" + "\n".join(
        "  " + l.split("\t")[-1] for l in (ROOT / "tools/vita/discs.tsv").read_text().splitlines() if l.startswith("elf\t")))
for name in ("SLPS_251.98", "LIBSSL.IRX"):
    (DECOMP / name).write_bytes(image.read_bytes(*entries[name]))
image.f.close()
must("linking decomp/", sys.executable, "scripts/import_decomp.py")
overlays = ROOT / "out" / "overlays"
overlays.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory() as t:
    must("the overlays", sys.executable, "-I", "tools/shift/extract_kingdom.py", iso, "--overlays", "--out", t)
    for f in Path(t).glob("*.x"):
        shutil.copyfile(f, overlays / f.name)
must("the symbol tables", "make", "--no-print-directory", "-C", DECOMP, "PY=" + sys.executable, "port-inputs")
print("prepare: ready. Next: bash tools/n3ds/release.sh")
