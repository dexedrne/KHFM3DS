/* The pictures of the game made into the chip's textures (texmake.h).
 *
 * A texture was made in 60 instructions a texel (2026-12-30: 30 ms for one of 512 x 256 with its smaller sizes, and Atlantica's sea is three such every
 * fourth picture).  The result here is the same to the bit; what is saved:
 *   - every size is kept in the chip's own order all the way (tiles of 8 x 8, within one the texels by quarters of quarters), where the four
 *     texels that make one of the next size lie side by side, and so do the sixteen a tile gives to the next size's
 *   - a byte of a 16-colour picture is two texels beside each other: a table gives both at once, another their sum
 *   - the mean of four weighs their colours by their alphas; where the four alphas are one, the usual, the weights fall out */
#include "texmake.h"
#include <string.h>
#define INLINE static inline __attribute__((always_inline))
#define L4(p) ({ uint32_t w_; memcpy(&w_, (p), 4); w_; }) /* (the processor reads a word from anywhere) */
#define B0(x) ((x) & 255)
#define B1(x) ((x) >> 8 & 255)
#define B2(x) ((x) >> 16 & 255)
#define B3(x) ((x) >> 24)

/* ---- the chip's forms.  A colour is RGBA8, red lowest, or, where all is solid, its three channels 10 bits apart: four of those add up in one word */
#define APART 0x0FF3FCFFu /* 8 bits at 0, 10 and 20 */
#define ROUND 0x00200802u /* 2 in each */
INLINE uint32_t as_565(uint32_t c) { return (c & 0xF8) << 8 | (c >> 5 & 0x7E0) | (c >> 19 & 31); }
INLINE uint32_t as_565a(uint32_t s) { return (s & 0xF8) << 8 | (s >> 7 & 0x7E0) | s >> 23; } /* (from the channels apart) */
INLINE uint32_t as_5551(uint32_t c) { return (c & 0xF8) << 8 | (c >> 5 & 0x7C0) | (c >> 18 & 0x3E) | c >> 31; }
INLINE uint32_t apart(uint32_t c) { return (c & 255) | (c & 0xFF00) << 2 | (c & 0xFF0000) << 4; }
INLINE uint32_t together(uint32_t s) { return (s & 255) | (s >> 2 & 0xFF00) | (s >> 4 & 0xFF0000); }

/* four texels' mean: colours weighed by alpha + 1, so clear texels do not darken edges; rounded.  (With one weight m for all, (m s + 2 m) / (4 m) is
 * (s + 2) / 4 rounded down, and the alpha's own rule gives it back) */
static uint32_t __attribute__((noinline)) mean_mixed(uint32_t c0, uint32_t c1, uint32_t c2, uint32_t c3) {
    const uint32_t c[4] = { c0, c1, c2, c3 };
    uint32_t a = 0, r = 0, g = 0, b = 0, k;
    for (k = 0; k < 4; k++) {
        const uint32_t m = (c[k] >> 24) + 1, rb = (c[k] & 0xFF00FF) * m;
        a += m; r += rb & 0xFFFF; b += rb >> 16; g += (c[k] >> 8 & 255) * m;
    }
    /* (32-bit sums of at most 256 * 1024 and a divisor of at most 1024: a 0.32 fraction rounded up divides them exactly; the processor has no division) */
    {
        static uint32_t over[1025];
        uint32_t f = over[a];
        if (!f) over[a] = f = (uint32_t)(((1ull << 32) + a - 1) / a);
        return (uint32_t)((uint64_t)(r + a / 2) * f >> 32) | (uint32_t)((uint64_t)(g + a / 2) * f >> 32) << 8 | (uint32_t)((uint64_t)(b + a / 2) * f >> 32) << 16 | (a - 2) / 4 << 24;
    }
}
INLINE uint32_t mean(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    const uint32_t x = (a ^ b) | (a ^ c) | (a ^ d);
    if (!x) return a;
    if (!(x >> 24)) {
        const uint32_t rb = (a & 0xFF00FF) + (b & 0xFF00FF) + (c & 0xFF00FF) + (d & 0xFF00FF) + 0x20002, g = (a & 0xFF00) + (b & 0xFF00) + (c & 0xFF00) + (d & 0xFF00) + 0x200;
        return (rb >> 2 & 0xFF00FF) | (g >> 2 & 0xFF00) | (a & 0xFF000000u);
    }
    return mean_mixed(a, b, c, d);
}

/* ---- from words in the chip's order: each size written out while the next is made of it, in the same memory (it is read four times as fast as it is
 * written, from the start on) */
INLINE uint32_t form_of(uint32_t c, int form, bool far) { return form == TM_RGBA8 ? __builtin_bswap32(c) : form == TM_5551 ? as_5551(c) : far ? as_565a(c) : as_565(c); }
INLINE void put4(void *out, unsigned at, int form, bool far, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    if (form == TM_RGBA8) {
        uint32_t *o = (uint32_t *)out + at;
        o[0] = __builtin_bswap32(a); o[1] = __builtin_bswap32(b); o[2] = __builtin_bswap32(c); o[3] = __builtin_bswap32(d);
    } else {
        uint32_t *o = (uint32_t *)(void *)((uint16_t *)out + at);
        o[0] = form_of(a, form, far) | form_of(b, form, far) << 16;
        o[1] = form_of(c, form, far) | form_of(d, form, far) << 16;
    }
}
INLINE void sizes(unsigned w, unsigned h, int form, bool far, unsigned levels, void *out, uint32_t *work) {
    unsigned x, y, q, k;
    uint32_t round = ROUND;
    __asm__("" : "+r"(round));
    for (; levels > 1; levels--, w /= 2, h /= 2) {
        uint32_t *to = work;
        for (y = 0; y < h / 8; y += 2)
            for (x = 0; x < w / 8; x += 2)
                for (q = 0; q < 4; q++) {
                    unsigned at = ((y + q / 2) * (w / 8) + x + q % 2) * 64;
                    for (k = 0; k < 16; k++, at += 4) {
                        const uint32_t a = work[at], b = work[at + 1], c = work[at + 2], d = work[at + 3];
                        put4(out, at, form, far, a, b, c, d);
                        *to++ = far ? (a + b + c + d + round) >> 2 & APART : mean(a, b, c, d);
                    }
                }
        out = (uint8_t *)out + w * h * (form == TM_RGBA8 ? 4 : 2);
    }
    for (k = 0; k < w * h; k += 4) put4(out, k, form, far, work[k], work[k + 1], work[k + 2], work[k + 3]);
}
static void sizes_565a(unsigned w, unsigned h, unsigned levels, void *out, uint32_t *work) { sizes(w, h, TM_565, true, levels, out, work); }
void tm_words(unsigned w, unsigned h, int form, unsigned levels, void *out, uint32_t *work) {
    if (form == TM_565) sizes(w, h, TM_565, false, levels, out, work);
    else if (form == TM_5551) sizes(w, h, TM_5551, false, levels, out, work);
    else sizes(w, h, TM_RGBA8, false, levels, out, work);
}

/* ---- an indexed picture: its tiles, and the next size's words made with them.  A byte's entry in a table holds all that is asked of it, 8 bytes read at
 * once.  16 colours, a byte two texels: them in the chip's form, and their channels' sums 10 bits apart with half the rounding in each; in the
 * two bits left 0 both clear, 1 both solid, 2 neither.  Soft alphas take 16 bytes: the forms are twice as long, and the alpha they share has its own
 * place (1 more: they share none).  256 colours: the texel's form, and its colour (apart where all are solid) */
static uint64_t cell[256];
static struct { uint64_t form, sum; } soft[256];
#define LOW(x) ((uint32_t)(x))
#define HIGH(x) ((uint32_t)((x) >> 32))
INLINE uint64_t get8(const uint8_t *t, uint32_t at) {
    uint64_t r;
#ifdef __arm__ /* (both words by one instruction: the compiler takes four) */
    __asm__("ldrd %0, %H0, [%1, %2]" : "=&r"(r) : "r"(t), "r"(at), "m"(*(const uint8_t (*)[4096])t));
#else
    memcpy(&r, t + at, 8);
#endif
    return r;
}
#define CELL(at) get8((const uint8_t *)cell, at)
#define SOFT(at, part) get8((const uint8_t *)&soft[0].part, at)
/* byte n of a word, times 8 and times 16 */
#define N8(w, n) ((n) ? (w) >> (8 * (n) - 3) & 0x7F8 : (w) << 3 & 0x7F8)
#define N16(w, n) ((n) ? (w) >> (8 * (n) - 4) & 0xFF0 : (w) << 4 & 0xFF0)

/* byte n of a row (a) and of the one under it (b): four texels, and the next size's one */
INLINE void two4(uint32_t a, uint32_t b, unsigned n, const uint32_t *lut, int form, bool next, uint32_t *o, uint32_t *to) {
    if (form == TM_RGBA8) {
        const uint64_t p = SOFT(N16(a, n), form), q = SOFT(N16(b, n), form);
        uint64_t s, t;
        ((uint64_t *)(void *)o)[0] = p;
        ((uint64_t *)(void *)o)[1] = q;
        if (!next) return;
        s = SOFT(N16(a, n), sum); t = SOFT(N16(b, n), sum);
        if (HIGH(s) == HIGH(t) && !(HIGH(s) & 1)) *to = together((LOW(s) + LOW(t)) >> 2) | HIGH(s);
        else *to = mean_mixed(lut[a >> (8 * n) & 15], lut[a >> (8 * n + 4) & 15], lut[b >> (8 * n) & 15], lut[b >> (8 * n + 4) & 15]);
    } else {
        const uint64_t p = CELL(N8(a, n)), q = CELL(N8(b, n));
        o[0] = LOW(p);
        o[1] = LOW(q);
        if (!next) return;
        if (form == TM_565) *to = (HIGH(p) + HIGH(q)) >> 2 & APART;
        else if (!((HIGH(p) ^ HIGH(q)) >> 30) && !(HIGH(p) >> 31)) *to = together((HIGH(p) + HIGH(q)) >> 2) | (HIGH(p) >> 30 ? 0xFF000000u : 0);
        else *to = mean_mixed(lut[a >> (8 * n) & 15], lut[a >> (8 * n + 4) & 15], lut[b >> (8 * n) & 15], lut[b >> (8 * n + 4) & 15]);
    }
}
INLINE void tile4(const uint8_t *const *r, unsigned at, const uint32_t *lut, int form, bool next, uint32_t *o, uint32_t *to) {
    const unsigned s = form == TM_RGBA8 ? 4 : 2;
    unsigned k;
    for (k = 0; k < 2; k++, r += 4, o += 8 * s, to += 8) { /* (four rows, by columns of a byte: the chip's order) */
        const uint32_t a = L4(r[0] + at), b = L4(r[1] + at), c = L4(r[2] + at), d = L4(r[3] + at);
        two4(a, b, 0, lut, form, next, o, to); two4(a, b, 1, lut, form, next, o + s, to + 1);
        two4(c, d, 0, lut, form, next, o + 2 * s, to + 2); two4(c, d, 1, lut, form, next, o + 3 * s, to + 3);
        two4(a, b, 2, lut, form, next, o + 4 * s, to + 4); two4(a, b, 3, lut, form, next, o + 5 * s, to + 5);
        two4(c, d, 2, lut, form, next, o + 6 * s, to + 6); two4(c, d, 3, lut, form, next, o + 7 * s, to + 7);
    }
}
/* bytes n and n + 1 of the two rows, a byte a texel */
INLINE void two8(uint32_t a, uint32_t b, unsigned n, uint32_t round, int form, bool next, uint32_t *o, uint32_t *to) {
    const uint64_t p = CELL(N8(a, n)), q = CELL(N8(a, n + 1)), r = CELL(N8(b, n)), s = CELL(N8(b, n + 1));
    if (form == TM_RGBA8) { o[0] = LOW(p); o[1] = LOW(q); o[2] = LOW(r); o[3] = LOW(s); }
    else { o[0] = LOW(p) | LOW(q) << 16; o[1] = LOW(r) | LOW(s) << 16; }
    if (next) *to = form == TM_565 ? (HIGH(p) + HIGH(q) + HIGH(r) + HIGH(s) + round) >> 2 & APART : mean(HIGH(p), HIGH(q), HIGH(r), HIGH(s));
}
INLINE void tile8(const uint8_t *const *r, unsigned at, uint32_t round, int form, bool next, uint32_t *o, uint32_t *to) {
    const unsigned s = form == TM_RGBA8 ? 4 : 2;
    unsigned k, n;
    for (k = 0; k < 2; k++, r += 4, at -= 8) for (n = 0; n < 2; n++, at += 4, o += 4 * s, to += 4) {
        uint32_t a = L4(r[0] + at), b = L4(r[1] + at);
        two8(a, b, 0, round, form, next, o, to); two8(a, b, 2, round, form, next, o + s, to + 1);
        a = L4(r[2] + at); b = L4(r[3] + at);
        two8(a, b, 0, round, form, next, o + 2 * s, to + 2); two8(a, b, 2, round, form, next, o + 3 * s, to + 3);
    }
}
INLINE unsigned index_at(const uint8_t *r, unsigned x, bool p4) { return p4 ? (x & 1 ? r[x / 2] >> 4 : r[x / 2] & 15) : r[x]; }
INLINE void tiles(const TmShape *s, bool p4, const uint32_t *lut, int form, bool next, uint32_t *o, uint32_t *work) {
    const unsigned w = s->w, h = s->h;
    unsigned x, y, i, j;
    uint32_t round = ROUND;
    __asm__("" : "+r"(round)); /* (a register's: the compiler would add its three bits one by one) */
    for (y = 0; y < h; y += 8)
        for (x = 0; x < w; x += 8, o += form == TM_RGBA8 ? 64 : 32) {
            uint8_t own[8][8];
            const uint8_t *rows[8], *const *r = s->ry + y;
            const uint16_t *c = s->cx + x;
            unsigned at = p4 ? c[0] / 2 : c[0];
            uint32_t *to = work + ((y / 16 * (w / 16) + x / 16) * 4 + (y / 8 & 1) * 2 + (x / 8 & 1)) * 16;
            if (c[7] != c[0] + 7 || (p4 && c[0] & 1)) { /* (a region's edge: its eight texels gathered first) */
                for (j = 0; j < 8; j++) {
                    for (i = 0; i < 8; i++) {
                        const unsigned v = index_at(r[j], c[i], p4);
                        if (!p4) own[j][i] = (uint8_t)v;
                        else if (i & 1) own[j][i / 2] |= (uint8_t)(v << 4);
                        else own[j][i / 2] = (uint8_t)v;
                    }
                    rows[j] = own[j];
                }
                r = rows;
                at = 0;
            }
            if (p4) tile4(r, at, lut, form, next, o, to);
            else tile8(r, at, round, form, next, o, to);
        }
}
#define WAY(name, p4, form) \
    static void name(const TmShape *s, const uint32_t *lut, bool next, uint32_t *o, uint32_t *work) { if (next) tiles(s, p4, lut, form, true, o, work); else tiles(s, p4, lut, form, false, o, work); }
WAY(p4_565, true, TM_565)
WAY(p4_5551, true, TM_5551)
WAY(p4_soft, true, TM_RGBA8)
WAY(p8_565, false, TM_565)
WAY(p8_5551, false, TM_5551)
WAY(p8_soft, false, TM_RGBA8)

void tm_indexed(const TmShape *s, bool p4, const uint32_t *lut, int form, unsigned levels, void *out, uint32_t *work) {
    const bool wide = form == TM_RGBA8, solid = form == TM_565, next = levels > 1;
    unsigned i;
    if (p4) for (i = 0; i < 256; i++) {
        const uint32_t a = lut[i & 15], b = lut[i >> 4], sum = apart(a) + apart(b) + ROUND / 2;
        if (wide) {
            soft[i].form = __builtin_bswap32(a) | (uint64_t)__builtin_bswap32(b) << 32;
            soft[i].sum = sum | (uint64_t)((a & 0xFF000000u) | ((a ^ b) >> 24 != 0)) << 32;
        } else cell[i] = (form_of(a, form, false) | form_of(b, form, false) << 16) | (uint64_t)(sum | (solid || (a ^ b) >> 24 ? 2u : a >> 31) << 30) << 32;
    } else for (i = 0; i < 256; i++) cell[i] = form_of(lut[i], form, false) | (uint64_t)(solid ? apart(lut[i]) : lut[i]) << 32;
    (p4 ? wide ? p4_soft : solid ? p4_565 : p4_5551 : wide ? p8_soft : solid ? p8_565 : p8_5551)(s, lut, next, out, work);
    if (!next) return;
    out = (uint8_t *)out + s->w * s->h * (wide ? 4 : 2);
    if (solid) sizes_565a(s->w / 2, s->h / 2, levels - 1, out, work);
    else tm_words(s->w / 2, s->h / 2, form, levels - 1, out, work);
}

void tm_has(const uint8_t *px, unsigned n, bool p4, uint32_t has[8]) {
    uint8_t seen[256];
    unsigned i, k;
    uint32_t all = 0;
    memset(seen, 0, sizeof seen);
    memset(has, 0, 32);
    for (i = 0; i + 4 <= n; ) {
        const unsigned to = p4 && n - i > 2048 ? i + 2048 : n & ~3u;
        for (; i < to; i += 4) { const uint32_t w = L4(px + i); seen[B0(w)] = seen[B1(w)] = seen[B2(w)] = seen[B3(w)] = 1; }
        if (p4) { /* (all sixteen seen: the rest adds none) */
            for (k = 0; k < 256; k++) if (seen[k]) all |= 1u << (k & 15) | 1u << (k >> 4);
            if (all == 0xFFFF) { has[0] = all; return; }
        }
    }
    for (; i < n; i++) seen[px[i]] = 1;
    if (p4) for (k = 0; k < 256; k++) { if (seen[k]) has[0] |= 1u << (k & 15) | 1u << (k >> 4); }
    else for (k = 0; k < 256; k++) if (seen[k]) has[k >> 5] |= 1u << (k & 31);
}

/* ---- one with its colours in it */
INLINE uint32_t held(uint32_t a) { return a >= 128 ? 255 : (a * 255 + 64) / 128; } /* 0x80 as 1.0 */
INLINE uint32_t texel(const uint8_t *r, unsigned x, bool is_short, bool own, bool raw, uint32_t a0, uint32_t *over) {
    uint32_t c;
    if (is_short) {
        const uint32_t p = ((const uint16_t *)(const void *)r)[x];
        return (p & 31) << 3 | (p & 0x3E0) << 6 | (p & 0x7C00) << 9 | (p >> 15 ? 0xFF000000u : a0);
    }
    c = ((const uint32_t *)(const void *)r)[x];
    if (c > *over) *over = c;
    if (raw) return c;
    if (!own) return (c & 0xFFFFFF) | a0;
    return (int32_t)c < 0 ? c | 0xFF000000u : (c & 0xFFFFFF) | held(c >> 24) << 24;
}
INLINE unsigned read_(const TmShape *s, bool is_short, bool own, bool raw, uint32_t a0, uint32_t *o) {
    uint32_t all = 0xFF000000u, any = 0, over = 0;
    unsigned x, y, i, j;
    for (y = 0; y < s->h; y += 8)
        for (x = 0; x < s->w; x += 8)
            for (i = 0; i < 64; i += 16) /* a quarter of the tile: four texels by four */
                for (j = 0; j < 4; j++, o += 4) {
                    const unsigned X = x + (i >> 4 & 1) * 4 + (j & 1) * 2, Y = y + (i >> 5) * 4 + (j >> 1) * 2;
                    const uint8_t *p = s->ry[Y], *q = s->ry[Y + 1];
                    const unsigned u = s->cx[X], v = s->cx[X + 1];
                    const uint32_t a = texel(p, u, is_short, own, raw, a0, &over), b = texel(p, v, is_short, own, raw, a0, &over),
                                   c = texel(q, u, is_short, own, raw, a0, &over), d = texel(q, v, is_short, own, raw, a0, &over);
                    all &= a & b & c & d;
                    any |= (a + 0x01000000u) | (b + 0x01000000u) | (c + 0x01000000u) | (d + 0x01000000u); /* (0 and 255 alone leave the top seven bits clear) */
                    o[0] = a; o[1] = b; o[2] = c; o[3] = d;
                }
    return (all >> 24 == 255) | (any < 0x02000000u) << 1 | (over > 0x80FFFFFFu) << 2;
}
unsigned tm_read(const TmShape *s, bool is_short, uint32_t alpha, bool raw, uint32_t *work) {
    const uint32_t a0 = held(alpha) << 24;
    if (is_short) return read_(s, true, false, false, a0, work);
    if (raw) return read_(s, false, false, true, 0, work);
    return alpha ? read_(s, false, false, false, a0, work) : read_(s, false, true, false, 0, work);
}
