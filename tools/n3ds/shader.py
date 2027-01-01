#!/usr/bin/env python3
"""host/n3ds/gpu.v.pica mesh.v.pica and map.v.pica (more programs in the same code) as a C header: shader.py OUT/gpu_shbin.h (in the devkitpro/devkitarm container)."""
import os, subprocess, sys, tempfile
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
tool = os.path.join(os.environ.get("DEVKITPRO", "/opt/devkitpro"), "tools", "bin", "picasso")
with tempfile.TemporaryDirectory() as d:
    subprocess.run([tool, "-o", d + "/a", "-h", d + "/h", os.path.join(root, "host", "n3ds", "gpu.v.pica"), os.path.join(root, "host", "n3ds", "mesh.v.pica"), os.path.join(root, "host", "n3ds", "map.v.pica")] + [os.path.join(root, "host", "n3ds", "fast%s.v.pica" % c) for c in "vcsmlt"] + [os.path.join(root, "host", "n3ds", "lit.v.pica")], check=True)
    code, names = open(d + "/a", "rb").read(), open(d + "/h").read()
os.makedirs(os.path.dirname(sys.argv[1]) or ".", exist_ok=True)
open(sys.argv[1], "w").write(names + "static const unsigned char gpu_shbin[] __attribute__((aligned(4))) = {%s};\n" % ",".join(map(str, code)))
