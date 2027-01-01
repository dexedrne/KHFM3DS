/* host/n3ds/texmake.c against gpu.c's long way (copied here: its loops, encode and halve), to the bit: random pictures, palettes, regions and sizes.
 *   cc -O1 -fno-strict-aliasing -Ihost/n3ds tools/n3ds/texmake_test.c host/n3ds/texmake.c -o texmake_test && ./texmake_test [rounds] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "texmake.h"
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8; typedef uint64_t u64;
static const u8 morton[64] = {
    0, 1, 4, 5, 16, 17, 20, 21, 2, 3, 6, 7, 18, 19, 22, 23, 8, 9, 12, 13, 24, 25, 28, 29, 10, 11, 14, 15, 26, 27, 30, 31,
    32, 33, 36, 37, 48, 49, 52, 53, 34, 35, 38, 39, 50, 51, 54, 55, 40, 41, 44, 45, 56, 57, 60, 61, 42, 43, 46, 47, 58, 59, 62, 63 };
static void encode(const u32 *in, unsigned w, unsigned h, int fmt, void *out) {
    unsigned x, y, i;
    for (y = 0; y < h; y += 8)
        for (x = 0; x < w; x += 8) {
            unsigned tile = (y * w + x * 8);
            for (i = 0; i < 64; i++) {
                u32 c = in[(y + i / 8) * w + x + i % 8], r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255, a = c >> 24;
                unsigned at = tile + morton[i];
                if (fmt == TM_RGBA8) ((u32 *)out)[at] = r << 24 | g << 16 | b << 8 | a;
                else if (fmt == TM_565) ((u16 *)out)[at] = (u16)(r >> 3 << 11 | g >> 2 << 5 | b >> 3);
                else ((u16 *)out)[at] = (u16)(r >> 3 << 11 | g >> 3 << 6 | b >> 3 << 1 | a >> 7);
            }
        }
}
static u32 mean(const u32 c[4]) {
    u32 a = 0, s[3] = { 0, 0, 0 };
    unsigned k;
    for (k = 0; k < 4; k++) {
        u32 m = (c[k] >> 24) + 1;
        a += m;
        s[0] += (c[k] & 255) * m; s[1] += (c[k] >> 8 & 255) * m; s[2] += (c[k] >> 16 & 255) * m;
    }
    return (s[0] + a / 2) / a | (s[1] + a / 2) / a << 8 | (s[2] + a / 2) / a << 16 | ((a - 2) / 4) << 24;
}
static void halve(u32 *px, unsigned w, unsigned h) {
    unsigned x, y;
    for (y = 0; y < h / 2; y++)
        for (x = 0; x < w / 2; x++) {
            u32 c[4] = { px[2 * y * w + 2 * x], px[2 * y * w + 2 * x + 1], px[(2 * y + 1) * w + 2 * x], px[(2 * y + 1) * w + 2 * x + 1] };
            px[y * (w / 2) + x] = mean(c);
        }
}
static u32 scale_alpha(u32 c, u32 alpha) {
    u32 a = alpha ? alpha : c >> 24;
    a = a >= 128 ? 255 : (a * 255 + 64) / 128;
    return (c & 0xFFFFFF) | a << 24;
}
static u32 rnd(void) { static u64 s = 88172645463325252ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (u32)(s >> 16); }
static u8 src[1024 * 1024 * 4 + 64];
static u32 work[512 * 512 + 16], work2[512 * 512 + 16], out[512 * 512 * 2], out2[512 * 512 * 2];
static unsigned pow2(unsigned n) { unsigned p = 8; while (p < n) p *= 2; return p; }
int main(int argc, char **argv) {
    unsigned rounds = argc > 1 ? (unsigned)atoi(argv[1]) : 4000, round, forms[4][3] = { { 0 } };
    for (round = 0; round < rounds; round++) {
        const unsigned kind = rnd() % 4; /* P4, P8, RGBA8, short */
        const unsigned sw = 8u << rnd() % 7, sh = 8u << rnd() % 6, look = rnd() % 4, flat = rnd() % 5 == 0;
        unsigned us = 0, un = sw, um = 0, vs = 0, vn = sh, vm = 0, w, h, x, y, i, levels, form, bytes, raw = 0, alpha = 0;
        u32 pal[256], lut[256], has[8] = { 0 }, all = 0xFF000000u, f = 0;
        bool half = true, over = false;
        static u16 cx[1024];
        static const u8 *ry[1024];
        TmShape s;
        if (rnd() % 3 == 0) { un = 1 + rnd() % sw; us = rnd() % (sw - un + 1); um = rnd() % 2; }
        if (rnd() % 3 == 0) { vn = 1 + rnd() % sh; vs = rnd() % (sh - vn + 1); vm = rnd() % 2; }
        w = pow2(un); h = pow2(vn);
        if (w * h > 512 * 512) continue;
        for (i = 0; i < 256; i++) { u32 a = rnd() % 6; pal[i] = (rnd() & 0xFFFFFF) | (look == 0 ? 0x80u : look == 1 ? (a < 2 ? 0 : 0x80u) : look == 2 ? rnd() % 129 : rnd() & 255) << 24; }
        bytes = kind == 0 ? (sw + 7) / 8 * 4 : kind == 1 ? (sw + 7) & ~7u : kind == 2 ? ((sw + 7) & ~7u) * 4 : ((sw + 7) & ~7u) * 2;
        { /* patches of one colour among noise, as pictures have */
            const unsigned run = 1 + rnd() % 64, some = 1 + rnd() % 256;
            if (kind < 2) for (i = 0; i < bytes * sh; ) { u8 v = (u8)(rnd() % some); unsigned n = 1 + rnd() % run; for (; n && i < bytes * sh; n--) src[i++] = kind ? v : (u8)(rnd() % 3 ? (v & 15) * 17 : v); }
            else if (kind == 2) for (i = 0; i < bytes * sh; ) { u32 v = pal[rnd() % some]; unsigned n = 1 + rnd() % run; for (; n && i < bytes * sh; n--, i += 4) memcpy(src + i, &v, 4); }
            else for (i = 0; i < bytes * sh; ) { u16 v = (u16)rnd(); unsigned n = 1 + rnd() % run; if (look == 0) v |= 0x8000; for (; n && i < bytes * sh; n--, i += 2) memcpy(src + i, &v, 2); }
        }
        if (kind == 2) { raw = rnd() % 4 == 0; if (!raw && rnd() % 3 == 0) alpha = 1 + rnd() % 255; }
        if (kind == 3 && rnd() % 2) alpha = 1 + rnd() % 255;
        for (i = 0; i < 256; i++) lut[i] = scale_alpha(pal[i], 0);
        /* the long way */
        if (kind < 2) {
            u32 seen[8];
            for (i = 0; i < bytes * sh; i++) if (kind) has[src[i] >> 5] |= 1u << (src[i] & 31); else has[0] |= 1u << (src[i] & 15) | 1u << (src[i] >> 4);
            tm_has(src, bytes * sh, !kind, seen);
            if (memcmp(seen, has, 32)) { printf("round %u: the colours it names\n", round); return 1; }
        }
        for (y = 0; y < h; y++) {
            const unsigned sy = vs + (vm ? (y < vn ? y : vn - 1u) : y % vn);
            ry[y] = src + sy * bytes;
            for (x = 0; x < w; x++) {
                const unsigned sx = us + (um ? (x < un ? x : un - 1u) : x % un);
                u32 c;
                cx[x] = (u16)sx;
                if (kind == 1) c = lut[ry[y][sx]];
                else if (kind == 0) c = lut[sx & 1 ? ry[y][sx / 2] >> 4 : ry[y][sx / 2] & 15];
                else if (kind == 2) { c = ((const u32 *)(const void *)ry[y])[sx]; if (c > 0x80FFFFFFu) over = true; if (!raw) c = scale_alpha(c, alpha); }
                else { const u32 p = ((const u16 *)(const void *)ry[y])[sx]; c = (p & 31) << 3 | (p >> 5 & 31) << 11 | (p >> 10 & 31) << 19; c = scale_alpha(c, p >> 15 ? 128 : alpha); }
                all &= c;
                if (c + 0x01000000u >= 0x02000000u) half = false;
                work[y * w + x] = c;
            }
        }
        if (kind < 2) { /* (its form by the colours the whole picture names) */
            all = 0xFFFFFFFFu; half = true;
            for (i = 0; i < 256; i++) if (has[i >> 5] >> (i & 31) & 1) { const u32 a = lut[i] >> 24; if (a != 255) all = 0; if (a && a != 255) half = false; }
        }
        form = all >> 24 == 255 ? TM_565 : half ? TM_5551 : TM_RGBA8;
        forms[kind][form]++;
        for (levels = 1; !flat && (w >> levels) >= 8 && (h >> levels) >= 8; levels++) ;
        memset(out, 0xEE, sizeof out);
        memset(out2, 0xEE, sizeof out2);
        { u8 *o = (u8 *)out; for (i = 0; i < levels; i++) { encode(work, w >> i, h >> i, (int)form, o); o += (w >> i) * (h >> i) * (form == TM_RGBA8 ? 4 : 2); if (i + 1 < levels) halve(work, w >> i, h >> i); } }
        s = (TmShape){ w, h, cx, ry };
        for (i = 0; i < 16; i++) work2[(kind < 2 ? w * h / 4 : w * h) + i] = 0xABCDEF01u;
        if (kind < 2) tm_indexed(&s, !kind, lut, (int)form, levels, out2, work2);
        else {
            f = tm_read(&s, kind == 3, alpha, raw, work2);
            if (f != ((all >> 24 == 255) | half << 1 | (kind == 2 && over) << 2)) { printf("round %u kind %u: what it holds: %u\n", round, kind, f); return 1; }
            tm_words(w, h, (int)form, levels, out2, work2);
        }
        if (memcmp(out, out2, sizeof out)) {
            for (i = 0; ((u8 *)out)[i] == ((u8 *)out2)[i]; i++) ;
            printf("round %u: kind %u form %u, %u x %u of %u x %u (%u+%u.%u, %u+%u.%u), %u sizes, raw %u alpha %u: byte %u\n", round, kind, form, w, h, sw, sh, us, un, um, vs, vn, vm, levels, raw, alpha, i);
            return 1;
        }
        for (i = 0; i < 16; i++) if (work2[(kind < 2 ? w * h / 4 : w * h) + i] != 0xABCDEF01u) { printf("round %u: past the work's end\n", round); return 1; }
    }
    printf("%u pictures, all the same; by kind and form:", rounds);
    for (round = 0; round < 12; round++) printf(" %u", forms[round / 3][round % 3]);
    printf("\n");
    return 0;
}
