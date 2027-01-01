"""The test app's icon, banner and sound, drawn here (no game art). art.py OUTDIR"""
import math, struct, sys, wave, zlib
D = sys.argv[1]
def png(path, w, h, f, ss=4):
    rows = b""
    for y in range(h):
        rows += b"\0"
        for x in range(w):
            c = [f((x + (i + .5) / ss) / w, (y + (j + .5) / ss) / h) for i in range(ss) for j in range(ss)]
            a = sum(p[3] for p in c)
            rows += bytes(int(sum(p[k] * p[3] for p in c) / a) if a else 0 for k in range(3)) + bytes([int(255 * a / len(c))])
    ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + ch(b"IDAT", zlib.compress(rows, 9)) + ch(b"IEND", b""))
def seg(px, py, ax, ay, bx, by):
    t = max(0, min(1, ((px - ax) * (bx - ax) + (py - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2)))
    return math.hypot(px - ax - t * (bx - ax), py - ay - t * (by - ay))
def badge(x, y):  # a navy tile, a gold ring and a white check mark; unit square
    if min(seg(x, y, .27, .52, .44, .69), seg(x, y, .44, .69, .75, .34)) < .062: return (255, 255, 255, 1)
    r = math.hypot(x - .5, y - .5)
    if .40 < r < .455: return (226, 178, 66, 1)
    return (28 + int(34 * (1 - y)), 62 + int(50 * (1 - y)), 140 + int(60 * (1 - y)), 1)
png(D + "/icon.png", 48, 48, badge)
def banner(x, y):
    u, v = (x * 256 - 72) / 112, (y * 128 - 8) / 112
    if not (0 <= u <= 1 and 0 <= v <= 1): return (0, 0, 0, 0)
    dx, dy = max(.16 - u, u - .84, 0), max(.16 - v, v - .84, 0)
    return badge(u, v) if math.hypot(dx, dy) <= .16 else (0, 0, 0, 0)
png(D + "/banner.png", 256, 128, banner, 3)
w = wave.open(D + "/sound.wav", "wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(32000)
s = b""
for i in range(32000 * 12 // 10):
    t = i / 32000; v = 0
    for at, f in ((0, 659.25), (.16, 987.77)):
        if t >= at: v += math.sin(2 * math.pi * f * (t - at)) * math.exp(-5 * (t - at)) * .22
    s += struct.pack("<hh", *[int(v * 32767 * min(1, (1.2 - t) * 20))] * 2)
w.writeframes(s); w.close()
