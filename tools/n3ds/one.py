#!/usr/bin/env python3
"""Compile the files named with the full build's own commands into its objects, and make weak what host/ovr replaces (build.py's replaced), for those that
tools/n3ds/profiled.py leaves as they are.  python3 -I tools/n3ds/one.py src/hand/vu0.c n3ds/fast.S"""
import json, os, subprocess, sys, types
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
text = open(os.path.join(ROOT, "tools", "n3ds", "build.py")).read()
m = types.ModuleType("b"); m.__file__ = os.path.join(ROOT, "tools", "n3ds", "build.py")
exec(compile(text[:text.index('if __name__ == "__main__" and sys.argv[1:2]')], m.__file__, "exec"), m.__dict__)
saved = json.load(open(os.path.join(ROOT, "out", "n3ds", "commands.json")))["compile"]
for n in sys.argv[1:]:
    c = saved[n]; m.prepared(c)
    r = subprocess.run(c, cwd=ROOT, capture_output=True, text=True)
    if r.returncode: sys.exit(n + ": " + r.stderr[-1500:])
    if n.startswith("src/"): m.replaced(c)
print("n3ds one: %d compiled" % (len(sys.argv) - 1))
