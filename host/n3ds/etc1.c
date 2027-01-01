/* A texture with a soft alpha into the chip's own compressed form (ETC1A4: 4 x 4 texels in 16 bytes, a quarter of RGBA8's room).  Both
 * sides are in the chip's order (8 x 8 tiles, each four 4 x 4 blocks), so 16 texels in a row are a block.  Each half of a block has a
 * base colour and a table of four steps lighter and darker, which move all three channels alike: the step nearest a texel's mean
 * difference from the base is its best one.  gpu.c uses it only where etc1a4_error() finds nothing to see. */
#include "etc1.h"

static const uint8_t step[8][2] = { { 2, 8 }, { 5, 17 }, { 9, 29 }, { 13, 42 }, { 18, 60 }, { 24, 80 }, { 33, 106 }, { 47, 183 } };
/* the i-th texel of a block: its column and row, and its place in the block's words (by columns) */
static const uint8_t col[16] = { 0, 1, 0, 1, 2, 3, 2, 3, 0, 1, 0, 1, 2, 3, 2, 3 }, row[16] = { 0, 0, 1, 1, 0, 0, 1, 1, 2, 2, 3, 3, 2, 2, 3, 3 };
static const uint8_t place[16] = { 0, 4, 1, 5, 8, 12, 9, 13, 2, 6, 3, 7, 10, 14, 11, 15 };
/* the halves' texels: side by side, one over the other */
static const uint8_t in_half[2][2][8] = { { { 0, 1, 2, 3, 8, 9, 10, 11 }, { 4, 5, 6, 7, 12, 13, 14, 15 } }, { { 0, 1, 2, 3, 4, 5, 6, 7 }, { 8, 9, 10, 11, 12, 13, 14, 15 } } };
static const uint32_t inverse[17] = { 0, 65536, 32768, 21846, 16384, 13108, 10923, 9363, 8192, 7282, 6554, 5958, 5462, 5042, 4682, 4370, 4096 };

typedef struct { uint32_t rb, g, n; } Sum; /* red << 16 | blue */

/* sum: each texel's three channels together, -1 a clear one's (any step will do) */
static uint32_t half(const int *sum, const uint8_t *at, int base, int *table) {
    int d[8], i, t, most = 0, from, to, best = 0x7FFFFFFF;
    uint32_t bits = 0;
    for (i = 0; i < 8; i++) {
        int v = sum[at[i]] < 0 ? 0 : sum[at[i]] - base, a = v < 0 ? -v : v;
        d[i] = v;
        if (a > most) most = a;
    }
    *table = 0;
    if (most > 3 * 5) { /* the tables whose large step is about the largest difference */
        for (t = 0; t < 7 && step[t][1] * 3 < most; t++) ;
        from = t > 1 ? t - 2 : 0;
        to = t;
        for (t = from; t <= to; t++) {
            const int a = step[t][0] * 3, z = step[t][1] * 3, m = (a + z) / 2;
            int e = 0;
            for (i = 0; i < 8 && e < best; i++) { int v = d[i] < 0 ? -d[i] : d[i]; v -= v > m ? z : a; e += v * v; }
            if (e < best) { best = e; *table = t; }
        }
    }
    {
        const int m = (step[*table][0] + step[*table][1]) * 3 / 2;
        for (i = 0; i < 8; i++) {
            int x = place[at[i]], v = d[i];
            if (v < 0) { bits |= 0x10000u << x; v = -v; }
            if (v > m) bits |= 1u << x;
        }
    }
    return bits;
}

static void block(const uint32_t *p, uint32_t *o) {
    Sum q[4] = { { 0, 0, 0 } }, h[2][2];
    int sum[16], i, k, flip, a[2][3], v[2][3], t0, t1, diff = 1;
    uint32_t hi, a0 = 0, a1 = 0, spread[2];
    for (i = 0; i < 16; i++) {
        const uint32_t c = p[i], al = ((c & 255) * 15 + 127) * 257 >> 16;
        if (place[i] < 8) a0 |= al << (4 * place[i]);
        else a1 |= al << (4 * (place[i] - 8));
        if (al) {
            Sum *s = &q[i >> 2];
            s->rb += (c >> 24) << 16 | (c >> 8 & 255);
            s->g += c >> 16 & 255;
            s->n++;
            sum[i] = (int)((c >> 24) + (c >> 16 & 255) + (c >> 8 & 255));
        } else sum[i] = -1;
    }
    o[0] = a0;
    o[1] = a1;
    if (!(a0 | a1)) { o[2] = o[3] = 0; return; } /* nothing to see */
#define ADD(z, x, y) z = (Sum){ x.rb + y.rb, x.g + y.g, x.n + y.n }
    ADD(h[0][0], q[0], q[2]); ADD(h[0][1], q[1], q[3]);
    ADD(h[1][0], q[0], q[1]); ADD(h[1][1], q[2], q[3]);
    for (k = 0; k < 2; k++) { /* the split whose halves differ the more from one another holds the more alike halves */
        const Sum *x = &h[k][0], *y = &h[k][1];
        spread[k] = 0;
        if (x->n && y->n) {
            int r = (int)((x->rb >> 16) * inverse[x->n] >> 16) - (int)((y->rb >> 16) * inverse[y->n] >> 16), g = (int)(x->g * inverse[x->n] >> 16) - (int)(y->g * inverse[y->n] >> 16),
                b = (int)((x->rb & 0xFFFF) * inverse[x->n] >> 16) - (int)((y->rb & 0xFFFF) * inverse[y->n] >> 16);
            spread[k] = (uint32_t)(r * r + g * g + b * b) * x->n * y->n;
        }
    }
    flip = spread[1] > spread[0];
    for (i = 0; i < 2; i++) {
        const Sum *s = h[flip][i].n ? &h[flip][i] : &h[flip][!i];
        const uint32_t f = inverse[s->n];
        a[i][0] = (int)(((s->rb >> 16) * f + 32768) >> 16);
        a[i][1] = (int)((s->g * f + 32768) >> 16);
        a[i][2] = (int)(((s->rb & 0xFFFF) * f + 32768) >> 16);
    }
    for (k = 0; k < 3; k++) {
        int d;
        v[0][k] = (a[0][k] * 31 + 127) * 257 >> 16;
        v[1][k] = (a[1][k] * 31 + 127) * 257 >> 16;
        d = v[1][k] - v[0][k];
        if (d < -4 || d > 3) diff = 0;
    }
    if (diff) {
        hi = 2u;
        for (k = 0; k < 3; k++) {
            hi |= (uint32_t)v[0][k] << (27 - 8 * k) | (uint32_t)((v[1][k] - v[0][k]) & 7) << (24 - 8 * k);
            a[0][k] = v[0][k] << 3 | v[0][k] >> 2;
            a[1][k] = v[1][k] << 3 | v[1][k] >> 2;
        }
    } else {
        hi = 0;
        for (k = 0; k < 3; k++) {
            int x = (a[0][k] * 15 + 127) * 257 >> 16, y = (a[1][k] * 15 + 127) * 257 >> 16;
            hi |= (uint32_t)x << (28 - 8 * k) | (uint32_t)y << (24 - 8 * k);
            a[0][k] = x * 17;
            a[1][k] = y * 17;
        }
    }
    o[2] = half(sum, in_half[flip][0], a[0][0] + a[0][1] + a[0][2], &t0) | half(sum, in_half[flip][1], a[1][0] + a[1][1] + a[1][2], &t1);
    o[3] = hi | (uint32_t)flip | (uint32_t)t0 << 5 | (uint32_t)t1 << 2;
}

void etc1a4_blocks(const uint32_t *p, unsigned n, void *dst) {
    uint32_t *o = dst, same = 0, was[4] = { 0, 0, 0, 0 };
    unsigned i;
    bool have = false;
    for (; n; n--, p += 16, o += 4) {
        const uint32_t c = p[0];
        for (i = 1; i < 16 && p[i] == c; i++) ;
        if (i < 16) { block(p, o); continue; }
        if (!have || same != c) { block(p, was); same = c; have = true; } /* one colour all over: often the last such block's */
        o[0] = was[0]; o[1] = was[1]; o[2] = was[2]; o[3] = was[3];
    }
}

void etc1a4_error(const uint32_t *p, const void *b, uint32_t *colour, uint32_t *alpha) {
    const uint32_t *o = b;
    uint32_t e = 0, ea = 0;
    int i, k;
    for (i = 0; i < 16; i++) {
        const uint32_t c = p[i], hi = o[3], at = place[i];
        const int al = (int)(c & 255), second = (hi & 1 ? row[i] : col[i]) >= 2, t = (int)(second ? hi >> 2 & 7 : hi >> 5 & 7);
        int m = step[t][o[2] >> at & 1], d = al - (int)(o[at >> 3] >> (4 * (at & 7)) & 15) * 17;
        if (o[2] >> (16 + at) & 1) m = -m;
        ea += (uint32_t)(d * d);
        for (d = 0, k = 0; k < 3; k++) {
            int s = 24 - 8 * k, x;
            if (hi & 2) {
                int z = (int)(hi >> s & 7);
                x = (int)(hi >> (s + 3) & 31);
                if (second) x += z > 3 ? z - 8 : z;
                x = x << 3 | x >> 2;
            } else x = (int)(second ? hi >> s & 15 : hi >> (s + 4) & 15) * 17;
            x += m;
            x = x < 0 ? 0 : x > 255 ? 255 : x;
            x -= (int)(c >> s & 255);
            d += x * x;
        }
        e += (uint32_t)(d * al / 255 * al / 255); /* (a half clear texel shows half its difference) */
    }
    *colour += e;
    *alpha += ea;
}
