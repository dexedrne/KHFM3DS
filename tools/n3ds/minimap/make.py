#!/usr/bin/env python3
"""python3 -I tools/n3ds/minimap/make.py DISC.iso AREAS.json CURRENT_MAPS OUT DRAW [K N] [TAG..]

The lower screen's minimaps, drawn from the game's own floors (draw.c), into the maps on the card: only the rows between header and bar change, and where Sora is
on them; and behind them the near view's own picture, twice as fine ("FINE").  The doors are the game's own: a piece of a room's collision with event number 100 + n starts script n of the world's file, and is a door when that
script sends the player to another place.  It stands across the doorway, so from above it is the straight line from wall to wall.
AREAS.json: which room file goes with which map (tag, key)."""
import json, math, struct, subprocess, sys
from pathlib import Path
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "shift"))
from extract_kingdom import Image, decompress, kh_hash, parse_idx  # noqa: E402
W, TOP, END, CALLS = 320, 58, 205, (59, 60, 130, 131, 496, 612, 274)  # (274: to the world map)

class Disc:
    def __init__(s, p):
        s.i = Image(Path(p)); f = s.i.root_files(); lba, n = f["KINGDOM.IDX"]; s.b = f["SYSTEM.CNF"][0]
        s.t = {h: (fl, a, z) for h, fl, a, z in parse_idx(s.i.read_bytes(lba, n))}
    def file(s, name):
        fl, a, z = s.t[kh_hash(name)]; raw = s.i.read_bytes(s.b + a, z)
        return decompress(raw) if fl & 1 else raw

def door_scripts(wdt):
    """the world script's numbers that send the player somewhere"""
    at, size = struct.unpack_from("<2I", wdt, 0x18); p = wdt[at:at + size]; out = set(); i = 0
    while 20 + 4 * i <= len(p):
        q = struct.unpack_from("<i", p, 16 + 4 * i)[0]
        if not 0 < q < len(p) - 16 or p[q:q + 3] != b"KGR": break
        q += 12; n = p[q]; q += 1
        for _ in range(n):
            lb = p[q]; q += 4
            for _ in range(lb):
                while q + 4 <= len(p):
                    op = p[q + 3]; a = p[q] | p[q + 1] << 8 | p[q + 2] << 16; q += 4
                    if op == 24 and a in CALLS: out.add(i)
                    if op == 5: break
        i += 1
    return out

def room(b, key):
    """corners and pieces of the collision that the map's name was made from"""
    for s in sorted({0} | {x for x in struct.unpack_from("<16I", b, 0) if 0 < x < len(b) - 64}):
        o, n = struct.unpack_from("<II", b, s + 16)
        if not 64 <= n < len(b) or s + o + 72 > len(b): continue
        t = b[s + o:s + o + n]; h = struct.unpack_from("<18I", t); vb = t[h[2]:h[2] + h[3]]; fb = t[h[6]:h[6] + h[7]]; fp = 2166136261
        if len(fb) < 20 or len(vb) < 12: continue
        for v in vb[:12] + fb[:8] + fb[-20:-12]: fp = ((fp ^ v) * 16777619) & 0xFFFFFFFF
        if f"{len(fb) // 20:04x}-{len(vb) // 12:04x}-{fp:08x}.map" == key:
            return [struct.unpack_from("<3f", vb, i) for i in range(0, len(vb), 12)], list(struct.iter_unpack("<4hhBBfI", fb))
    raise SystemExit(f"{key}: not in its room's file")

def surfaces(V, F, tag, scripts):
    floor, ev = [], {}
    for *ix, _, act, _, _, fg in F:
        v = [V[i] for i in ix if 0 <= i < len(V)]
        if len(v) < 3: continue
        if act:
            if act - 100 in scripts: ev.setdefault(act, []).append(v)
            continue
        a, q, c = v[:3]; ab = [q[i] - a[i] for i in range(3)]; ac = [c[i] - a[i] for i in range(3)]
        n = (ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2], ab[0] * ac[1] - ab[1] * ac[0]); ar = math.hypot(*n)
        if ar < 1 or n[1] < .6 * ar or n[1] > 8e6: continue
        if tag in ("di00_01", "di00_03", "dh00_03") and fg in (0x10150, 0x20290100, 0x280000): continue
        floor.append(v)
    return floor, ev

def apart(pieces):
    """one number may stand at several doors: the pieces that touch, or lie over one another, belong together"""
    box = lambda c: (min(p[0] for v in c for p in v), min(p[2] for v in c for p in v), max(p[0] for v in c for p in v), max(p[2] for v in c for p in v)); out = []
    for v in pieces:
        near = [c for c in out if any(math.dist(p, q) < 2 for u in c for p in u for q in v)]
        for c in near: out.remove(c)
        out.append([v] + [u for c in near for u in c])
    again = True
    while again:
        again = False
        for i in range(len(out)):
            for j in range(i):
                a, b = box(out[i]), box(out[j])
                if a[0] <= b[2] + 110 and b[0] <= a[2] + 110 and a[1] <= b[3] + 110 and b[1] <= a[3] + 110: out[j] += out.pop(i); again = True; break
            if again: break
    return [[p for v in c for p in v] for c in out]

def segment(pts, mid):
    """an upright sheet from above: its two ends.  A box: its long side towards the room"""
    xz = [(p[0], p[2]) for p in pts]; cx = sum(x for x, _ in xz) / len(xz); cz = sum(z for _, z in xz) / len(xz)
    sxx = sum((x - cx) ** 2 for x, _ in xz); szz = sum((z - cz) ** 2 for _, z in xz); sxz = sum((x - cx) * (z - cz) for x, z in xz)
    a = .5 * math.atan2(2 * sxz, sxx - szz); ux, uz = math.cos(a), math.sin(a)
    al = [(x - cx) * ux + (z - cz) * uz for x, z in xz]; ac = [-(x - cx) * uz + (z - cz) * ux for x, z in xz]
    if abs(uz) < .11: ux, uz = 1, 0
    if abs(ux) < .11: ux, uz = 0, 1
    al = [(x - cx) * ux + (z - cz) * uz for x, z in xz]; ac = [-(x - cx) * uz + (z - cz) * ux for x, z in xz]; side = 0
    wide = max(ac) - min(ac)
    if wide > 12: side = max(ac) if -(mid[0] - cx) * uz + (mid[1] - cz) * ux > 0 else min(ac)
    return [(cx + ux * t - uz * side, cz + uz * t + ux * side) for t in (min(al), max(al))], max(al) - min(al), wide

def fine(px):
    """the near view's picture (640 x 294, RGB565) as a section behind the map's others: "FINE", how many colours, the colours, a byte for each point"""
    v = struct.unpack(f"<{len(px) // 2}H", px); n = {}
    for c in v: n[c] = n.get(c, 0) + 1
    pal = sorted(n, key=lambda c: -n[c]); rgb = lambda c: ((c >> 11) * 2, c >> 5 & 63, (c & 31) * 2); to = {}
    for c in pal[256:]: to[c] = min(range(256), key=lambda i: sum((a - b) ** 2 for a, b in zip(rgb(pal[i]), rgb(c))))
    pal = pal[:256]; to.update((c, i) for i, c in enumerate(pal))
    return b"FINE" + struct.pack("<I256H", len(pal), *pal, *[0] * (256 - len(pal))) + bytes(to[c] for c in v), len(n)

def main():
    disc, areas, cur, dest, draw = sys.argv[1:6]; k, n = map(int, sys.argv[6:8]) if len(sys.argv) > 7 else (0, 1); only = sys.argv[8:]
    d = Disc(disc); cur, dest = Path(cur), Path(dest); dest.mkdir(parents=True, exist_ok=True); keys = {}; ws = {}; info = {}
    for r in json.loads(Path(areas).read_text()): keys.setdefault(r["key"], []).append(r["tag"])
    for key, tags in sorted(keys.items())[k::n]:
        if only and not set(only) & set(tags): continue
        tag = tags[0]; w = tag[:2]
        if w not in ws: ws[w] = door_scripts(d.file(w + ".wdt"))
        V, F = room(d.file(tag + ".bin"), key); floor, ev = surfaces(V, F, tag, ws[w])
        P = [p for v in floor for p in v]; mid = (sum(p[0] for p in P) / len(P), sum(p[2] for p in P) / len(P)); doors = []
        for pts in (c for _, v in sorted(ev.items()) for c in apart(v)):
            x0, x1, z0, z1 = min(p[0] for p in pts), max(p[0] for p in pts), min(p[2] for p in pts), max(p[2] for p in pts); (s, long, thick) = segment(pts, mid)
            if thick > 40 and long > 900: continue  # a zone to fall through, no door
            if thick > 40 and (long < 1.6 * thick or max(x1 - x0, z1 - z0) < 1.6 * min(x1 - x0, z1 - z0) and len(pts) > 16):
                s = [(x0, z0), (x1, z1), "p"]
                if any(len(t) > 2 and min(x1, t[1][0]) - max(x0, t[0][0]) > .5 * min(x1 - x0, t[1][0] - t[0][0]) and min(z1, t[1][1]) - max(z0, t[0][1]) > .5 * min(z1 - z0, t[1][1] - t[0][1]) for t in doors): continue  # (up and down the same stairs)
            if not any(max(math.dist(s[0], t[0]), math.dist(s[1], t[1])) < 60 or max(math.dist(s[0], t[1]), math.dist(s[1], t[0])) < 60 for t in doors if len(t) == len(s)): doors.append(s)
        xs = [p[0] for p in P]; zs = [p[2] for p in P]
        f = min((W - 22) / (max(xs) - min(xs)), (END - TOP - 16) / (max(zs) - min(zs)))
        ox, oy = W / 2 - f * (min(xs) + max(xs)) / 2, (END - TOP) / 2 + f * (min(zs) + max(zs)) / 2
        q = dest / (key + ".txt"); o = dest / (key + ".raw"); o2 = dest / (key + ".raw2")
        for go in (0, 1, 2):
          t = [f"f {len(v)} " + " ".join(f"{ox + p[0] * f:.3f} {oy - p[2] * f:.3f} {p[1]:.1f}" for p in v) for v in floor]
          t += [("p " if len(s) > 2 else "d ") + " ".join(f"{ox + q[0] * f:.3f} {oy - q[1] * f:.3f}" for q in s[:2]) for s in doors]
          q.write_text("\n".join(t) + "\n"); r = subprocess.run([draw, q, o, "look" if go < 2 else o2], check=True, capture_output=True, text=True).stdout.split(); n_ = int(r[4])
          if go < 2:  # (crumbs of floor far away are gone by now: what is left fills the place)
            x0, y0, x1, y1 = map(float, r[:4])
            if x1 <= x0 or y1 <= y0: continue
            k_ = min((W - 26) / (x1 - x0), (END - TOP - 20) / (y1 - y0)); ox, oy, f = W / 2 + k_ * (ox - (x0 + x1) / 2), (END - TOP) / 2 + k_ * (oy - (y0 + y1) / 2), f * k_
        hud = bytearray((cur / key).read_bytes()); px = o.read_bytes(); assert hud[:4] == b"KFM1" and len(px) == W * (END - TOP) * 2
        hud[16 + TOP * W * 2:16 + END * W * 2] = px; struct.pack_into("<3f", hud, 4, ox, oy + TOP, f); fx, nc = fine(o2.read_bytes()); assert len(hud) == 185620; (dest / key).write_bytes(hud + fx); q.unlink(); o.unlink(); o2.unlink(); info[key] = [tags, n_, nc]
    print(json.dumps(info))
main()
