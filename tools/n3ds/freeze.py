#!/usr/bin/env python3
"""Reads /3ds/kh1/freeze.bin, the draws the graphics chip was given when it stopped (host/n3ds/draw.c black_box), and looks for numbers
that could stop it: python3 -I tools/n3ds/freeze.py freeze.bin [HEAD_BYTES]   (the log names a head's size)"""
import math, struct, sys

d = open(sys.argv[1], 'rb').read()
HEAD = int(sys.argv[2]) if len(sys.argv) > 2 else 0
assert d[:8] == b'KH1FREEZ'
at, draws, odd, big = 8, 0, 0, 0
while at + 16 <= len(d):
    kind, nv, nmat, mlo = struct.unpack_from('<4I', d, at); at += 16
    if kind == 7:
        print('target %d kind %d, %d x %d, clear %d' % struct.unpack_from('<5I', d, at)); at += 20; continue
    if kind not in (8, 9): print('order', kind, 'at', at); break
    head = d[at:at + HEAD]; at += HEAD
    m = struct.unpack_from('<%df' % (16 * (nmat - mlo)), d, at); at += 64 * (nmat - mlo)
    draws += 1
    why = set()
    if any(not math.isfinite(x) for x in m): why.add('a matrix with no number')
    lo_w = math.inf; hi = 0
    for i in range(nv):
        x, y, z, s, t, q, c, f, mi, _, _ = struct.unpack_from('<6fI4B', d, at + 32 * i)
        for n, v in (('x', x), ('y', y), ('z', z), ('s', s), ('t', t), ('q', q)):
            if not math.isfinite(v): why.add('%s no number' % n)
            elif v and abs(v) < 1e-18: why.add('%s %.2g' % (n, v))
            elif abs(v) > 1e15: why.add('%s %.2g' % (n, v))
        k = (mi & 63) - mlo
        if nmat and not 0 <= k < nmat - mlo: why.add('matrix %d of %d..%d' % (mi & 63, mlo, nmat)); continue
        if nmat:
            r = m[k * 16:k * 16 + 16]
            p = [r[j * 4] * x + r[j * 4 + 1] * y + r[j * 4 + 2] * z + r[j * 4 + 3] for j in range(4)]
            if any(not math.isfinite(v) for v in p): why.add('a corner with no place')
            else:
                hi = max(hi, max(abs(v) for v in p)); lo_w = min(lo_w, abs(p[3]))
                if p[3] == 0: why.add('w 0')
    at += 32 * nv
    if hi > 1e7: why.add('a corner at %.2g' % hi)
    if nv % 3: why.add('%d corners' % nv)
    if why:
        odd += 1
        print('draw %3d: %5d corners, %2d matrices (kind %d): %s' % (draws, nv, nmat, kind, ', '.join(sorted(why))[:300]))
print('%d draws, %d with something odd, %d of %d bytes read' % (draws, odd, at, len(d)))
