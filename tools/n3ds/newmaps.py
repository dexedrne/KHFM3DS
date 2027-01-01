#!/usr/bin/env python3
"""python3 -I tools/n3ds/newmaps.py CURRENT_MAPS NEW_MAPS OUT

The owner's new minimaps (NEW_MAPS: whole-screen KFM1 pictures, and .ent files with the exits of each room) into the lower screen as it is (CURRENT_MAPS: the
same with the header, the concept art, the bottom bar and the room's name).  Only the rows between header and bar change, and where Sora is on them.
Made smaller, the thin outline is drawn anew around the shape: point by point it lost whole sides."""
import struct, sys
from pathlib import Path
W, H, TOP, END, HEAD = 320, 240, 58, 205, struct.Struct("<4s3f")
DARK, EDGE, N = 0x0883, 0xC6DD, 6

def fit(px, lines):
    pts = [(i % W, i // W) for i, v in enumerate(px) if v != DARK]
    xs = [x for x, _ in pts] + [v for l in lines for v in (l[0], l[2])]
    ys = [y for _, y in pts] + [v for l in lines for v in (l[1], l[3])]
    l, t, r, b = min(xs), min(ys), max(xs) + 1, max(ys) + 1
    f = min((W - 18) / (r - l), (END - TOP - 12) / (b - t))
    return f, W / 2 - f * (l + r) / 2, (END + TOP) / 2 - f * (t + b) / 2

def smaller(px, f, tx, ty):
    rows = END - TOP
    inside = [[False] * W for _ in range(rows)]
    fill = [[None] * W for _ in range(rows)]
    ux = [[int(((x + (k + .5) / N) - tx) / f // 1) for k in range(N)] for x in range(W)]
    uy = [[int(((y + TOP + (k + .5) / N) - ty) / f // 1) for k in range(N)] for y in range(rows)]
    for y in range(rows):
        for x in range(W):
            n = c = r = g = b = 0
            for sy in uy[y]:
                if not 0 <= sy < H: continue
                for sx in ux[x]:
                    if not 0 <= sx < W: continue
                    v = px[sy * W + sx]
                    if v == DARK: continue
                    n += 1
                    if v == EDGE: continue
                    c += 1; r += v >> 11; g += v >> 5 & 63; b += v & 31
            if c: fill[y][x] = (r + c // 2) // c << 11 | (g + c // 2) // c << 5 | (b + c // 2) // c
            inside[y][x] = 2 * n >= N * N
    out = [DARK] * (W * rows)
    for y in range(rows):
        for x in range(W):
            if not inside[y][x]: continue
            edge = not (0 < x < W - 1 and 0 < y < rows - 1 and inside[y][x - 1] and inside[y][x + 1] and inside[y - 1][x] and inside[y + 1][x])
            v = EDGE if edge else fill[y][x]
            if v is None: # (only outline was there: a wall between two parts, or a corner)
                v = next((fill[y + dy][x + dx] for d in range(1, 4) for dy in range(-d, d + 1) for dx in range(-d, d + 1)
                          if 0 <= y + dy < rows and 0 <= x + dx < W and fill[y + dy][x + dx] is not None), EDGE)
            out[y * W + x] = v
    return out

def main():
    cur, new, dest = map(Path, sys.argv[1:4]); dest.mkdir(parents=True, exist_ok=True); n = m = 0
    exits = {}
    for p in new.glob("*.ent"): exits.setdefault(p.stem[6:], []).append(p)
    for p in sorted(new.glob("*.map")):
        b = p.read_bytes(); magic, ox, oy, s = HEAD.unpack_from(b)
        hud = bytearray((cur / p.name).read_bytes())
        if magic != b"KFM1" or len(b) != 16 + W * H * 2 or hud[:4] != magic: sys.exit(f"{p.name}: not a map")
        px = struct.unpack("<%dH" % (W * H), b[16:]); lines = {}
        for q in exits.get(p.stem, []):
            d = q.read_bytes(); k = struct.unpack_from("<H", d, 4)[0]
            if d[:4] != b"ENT1" or len(d) != 6 + 8 * k: sys.exit(f"{q.name}: not a list of exits")
            lines[q] = list(struct.iter_unpack("<4H", d[6:]))
        f, tx, ty = fit(px, [l for v in lines.values() for l in v])
        hud[16 + TOP * W * 2:16 + END * W * 2] = struct.pack("<%dH" % (W * (END - TOP)), *smaller(px, f, tx, ty))
        HEAD.pack_into(hud, 0, magic, ox * f + tx, oy * f + ty, s * f)
        (dest / p.name).write_bytes(hud); n += 1
        for q, v in lines.items():
            (dest / q.name).write_bytes(b"ENT1" + struct.pack("<H", len(v)) + b"".join(struct.pack("<4H", *(round(c * f + (ty if i & 1 else tx)) for i, c in enumerate(l))) for l in v)); m += 1
    print(n, "maps,", m, "lists of exits")
main()
