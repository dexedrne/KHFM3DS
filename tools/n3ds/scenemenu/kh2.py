#!/usr/bin/env python3
"""The scene's pause of Kingdom Hearts II out of the owner's own discs: /3ds/kh1/kh2pause.bin for host/n3ds/scenemenu.h.  It holds game data: for the owner's
own card only, never to be shared or put into the build.
  python3 kh2.py KH2.iso KH1.iso SOUNDS_DIR OUT.bin        SOUNDS_DIR: open.pcm move.pcm take.pcm back.pcm no.pcm, 16 bit, 48,000, one side (may be missing)"""
import os, struct, sys
sys.path.insert(0, os.environ["KH2PY"]); sys.path.insert(0, os.environ["KH1PY"])      # the readers of the two discs: kh2.py pic.py seq.py, extract_kingdom.py
import kh2, pic, seq, words
def tiled(px, w, h):
    o = bytearray(w*h*4)
    for y in range(h):
        for x in range(w):
            m = sum(((x >> k & 1) << 2*k) | ((y >> k & 1) << 2*k + 1) for k in range(3)); i = ((y >> 3)*(w >> 3) + (x >> 3))*64 + m; r, g, b, a = px[y*w + x]; o[i*4:i*4+4] = bytes((a, b, g, r))
    return bytes(o)
E = kh2.bar(kh2.read("menu/fm/pause.2ld")); W, H, _, _, T = pic.imgd(pic.imgz(E[0][2])[0]); assert (W, H) == (64, 64)
S = 128; px = [(0, 0, 0, 0)]*(S*S)
for y in range(64):
    for x in range(64): r, g, b, a = T[y*64 + x]; px[y*S + x] = (r, g, b, min(255, a*255//128))
def small(w, W2, H2):      # by areas: every dot of the screen the mean of what lies under it
    h, n = len(w), len(w[0]); o = []
    for y in range(H2):
        for x in range(W2):
            x0, x1, y0, y1 = x*n/W2, (x + 1)*n/W2, y*h/H2, (y + 1)*h/H2; s = t = 0
            for j in range(int(y0), min(h, int(y1 + .999))):
                for i in range(int(x0), min(n, int(x1 + .999))): q = (min(j + 1, y1) - max(j, y0))*(min(i + 1, x1) - max(i, x0)); s += w[j][i]*q; t += q
            o.append(min(255, int(s/t*1.12 + .5)))
    return o
R = []
for t, y0 in (("Continue", 66), ("Skip Scene", 82)):
    w = words.word(t); n = (len(w[0]) + 1)//2; m = small(w, n, 12); R += [y0, n]
    for y in range(12):
        for x in range(n): px[(y0 + y)*S + x] = (m[y*n + x],)*4      # (their share already in: host/n3ds/scenemenu.h sm_part)
L = E[1][2]; so = struct.unpack_from("<I", L, struct.unpack_from("<I", L, 0x1c)[0])[0]; q = L[so:]; c = struct.unpack_from("<10I", q, 8); sz = (44, 20, 4, 144, 36)
WHERE = [float(v) for v in os.environ.get("K2WHERE", "256 160 208 32 0.5 70 -7 0").split()]      # the middle, PAUSE's line, the first choice's, from one to the next, how dark, the glow's place, room for two
out = bytearray(4 + 20 + 28 + 16 + 32); at = []
for k in range(5): at.append(len(out)); out += q[c[2*k+1]:c[2*k+1] + c[2*k]*sz[k]]; out += b"\0"*(-len(out) % 16)
at.append(len(out)); out += tiled(px, S, S); at.append(len(out)); names = "open move take back no".split(); head = len(out); out += b"\0"*(8*len(names))
for i, n in enumerate(names):
    f = os.path.join(sys.argv[3], n + ".pcm"); d = open(f, "rb").read() if os.path.exists(f) else b""; struct.pack_into("<2I", out, head + 8*i, len(out), len(d)//2); out += d
struct.pack_into("<4s5I7I4I8f", out, 0, b"KH2P", *(c[2*k] for k in range(5)), *at, *R, *WHERE); open(sys.argv[4], "wb").write(out); print(len(out), "bytes; sounds", [struct.unpack_from("<I", out, head + 8*i + 4)[0] for i in range(5)], "words", R)
