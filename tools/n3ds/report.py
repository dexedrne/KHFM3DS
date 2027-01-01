#!/usr/bin/env python3
"""Shows a report the 3DS build saved (host/n3ds/gpu.c gpu_textures; a tap on the lower screen).

    python3 -I tools/n3ds/report.py REPORT_NN OUTDIR

For each texture of the picture: what the graphics chip has in its memory, decoded, and the same texture made here from the
source and palette saved with it.  A line says whether they agree.  Writes PNGs: chip on the left, source on the right.
The files hold the game's pictures: never commit or share them.
"""
import os, struct, sys, zlib

MORTON = [0, 1, 4, 5, 16, 17, 20, 21, 2, 3, 6, 7, 18, 19, 22, 23, 8, 9, 12, 13, 24, 25, 28, 29, 10, 11, 14, 15, 26, 27, 30, 31,
          32, 33, 36, 37, 48, 49, 52, 53, 34, 35, 38, 39, 50, 51, 54, 55, 40, 41, 44, 45, 56, 57, 60, 61, 42, 43, 46, 47, 58, 59, 62, 63]


def png(path, w, h, rgba):
    raw = b''.join(b'\0' + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))
    c = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + c(b'IDAT', zlib.compress(raw)) + c(b'IEND', b''))


def chip(data, w, h, fmt):
    """the first level: RGBA8 0, RGB565 3, RGBA5551 2 (GPU_TEXCOLOR)"""
    out = bytearray(w * h * 4)
    n = 4 if fmt == 0 else 2
    px = struct.unpack('<%d%s' % (w * h, 'I' if n == 4 else 'H'), data[:w * h * n])
    for y in range(h):
        for x in range(w):
            c = px[(y & ~7) * w + (x & ~7) * 8 + MORTON[(y & 7) * 8 + (x & 7)]]
            if fmt == 0: r, g, b, a = c >> 24, c >> 16 & 255, c >> 8 & 255, c & 255
            elif fmt == 3: r, g, b, a = (c >> 11) << 3, (c >> 5 & 63) << 2, (c & 31) << 3, 255
            else: r, g, b, a = (c >> 11) << 3, (c >> 6 & 31) << 3, (c >> 1 & 31) << 3, 255 * (c & 1)
            o = (y * w + x) * 4
            out[o:o + 4] = bytes((r, g, b, a))
    return out


def source(px, w, h, fmt, pal):
    """KH1_TEXFMT: RGBA8 1, A1B5G5R5 2, P8 3, P4 4"""
    out = bytearray(w * h * 4)
    s = (w + 7) & ~7
    p = [(c & 255, c >> 8 & 255, c >> 16 & 255, 255 if (c >> 24) >= 128 else ((c >> 24) * 255 + 64) // 128) for c in pal] if pal else None
    for y in range(h):
        for x in range(w):
            if fmt == 3: q = p[px[y * s + x]]
            elif fmt == 4: b = px[y * s // 2 + x // 2]; q = p[b >> 4 if x & 1 else b & 15]
            elif fmt == 1: c = struct.unpack_from('<I', px, (y * s + x) * 4)[0]; q = (c & 255, c >> 8 & 255, c >> 16 & 255, min(255, (c >> 24) * 2))
            else: c = struct.unpack_from('<H', px, (y * s + x) * 2)[0]; q = ((c & 31) << 3, (c >> 5 & 31) << 3, (c >> 10 & 31) << 3, 255)
            out[(y * w + x) * 4:(y * w + x) * 4 + 4] = bytes(q)
    return out


def main(name, outdir):
    os.makedirs(outdir, exist_ok=True)
    d = open(name + '.tex', 'rb').read()
    at = 0
    while at < len(d):
        H = struct.unpack_from('<16I', d, at)
        at += 64
        assert H[0] == 0x31584554, 'not a report'
        i, w, h, fmt, levels, n, vram, param, lod, addr, src, wh, sf, sn, pal = H[1:]
        data = d[at:at + n]; at += n
        px = d[at:at + sn]; at += sn
        pl = None
        if pal != 0xFFFFFFFF: pl = struct.unpack_from('<256I', d, at); at += 1024
        sw, sh = wh & 0xFFFF, wh >> 16
        a = chip(data, w, h, fmt)
        same = 'source not kept'
        if sn and (sf < 3 or pl):
            b = source(px, sw, sh, sf, pl)
            png('%s/tex_%03d_source.png' % (outdir, i), sw, sh, bytes(b))
            if (sw, sh) == (w, h):
                bad = sum(1 for k in range(0, len(a), 4) if max(abs(a[k + c] - (b[k + c] if c == 3 and fmt == 0 else b[k + c] & 0xF8 if c < 3 else (255 if b[k + 3] else 0))) for c in range(4)) > 8)
                same = 'same' if not bad else '%.1f%% of its texels differ' % (100 * bad / (w * h))
            else: same = 'a part of %d x %d' % (sw, sh)
        png('%s/tex_%03d_chip.png' % (outdir, i), w, h, bytes(a))
        print('entry %3d: %4d x %-4d format %d, %d smaller, %7d bytes at %08x%s, source %d (%d x %d, form %d): %s' % (i, w, h, fmt, levels, n, addr, ' (video memory)' if vram else '', src, sw, sh, sf, same))


if __name__ == '__main__':
    if len(sys.argv) != 3: sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
