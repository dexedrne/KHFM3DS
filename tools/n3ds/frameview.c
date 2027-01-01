/* Draws a frame written by framedump.c in software: the reference picture the 3DS's GPU renderer is compared with.
 *
 *   cc -O2 -o frameview tools/n3ds/frameview.c -lm
 *   frameview FRAME.kf3 OUT_PREFIX [-l] [WxH]   one OUT_PREFIX_NN.ppm a render target; -l lists the draws; WxH the main
 *                                               target's size instead of its own (400x240: the 3DS's top screen)
 *
 * It follows the GS's own steps on 8-bit values (host/port/shadergen.c is the source for each), so what it draws is what
 * the port's exact shaders would.  Left out: a target's contents from the frame before, copies and uploads into a target. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef int32_t s32;
typedef float f32;

#include "../../host/n3ds/kf3.h"
typedef Kf3Shader Shader;
typedef Kf3Draw Head;
typedef struct { u32 w, h, texa; const u32 *px; } Tex;
typedef struct { u32 w, h, rt, used, w0, h0; u8 *c; f32 *z; } Target;     /* colour as the GS has it: alpha 0x80 is 1.0 */
typedef struct { f32 x, y, z, w, s, t, q, r, g, b, a, f; } V;     /* x, y, z, w in clip space */

static Tex tex[1024];
static Target tgt[33];
static Target *cur;
static u32 n_px, main_w, main_h;
static int probe_x = -1, probe_y = -1; /* chipview.c -p X,Y: every layer over one pixel of the 3D target */

static f32 clampf(f32 v, f32 a, f32 b) { return v < a ? a : v > b ? b : v; }

static void texel(const Head *d, int x, int y, f32 o[4]) {
    if (d->src) {
        const Target *t = &tgt[d->src - 1];
        const u8 *p;
        if (!t->c) { o[0] = o[1] = o[2] = 0; o[3] = 128; return; }
        x = x < 0 ? 0 : x >= (int)t->w ? (int)t->w - 1 : x;
        y = y < 0 ? 0 : y >= (int)t->h ? (int)t->h - 1 : y;
        p = t->c + (y * t->w + x) * 4;
        o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = p[3];
        return;
    }
    {
        const Tex *t = &tex[d->tex];
        int w = (int)t->w, h = (int)t->h;
        u32 c;
        if (d->shade_u == 2) x = (x & d->ulo) | d->uhi;
        if (d->shade_v == 2) y = (y & d->vlo) | d->vhi;
        x = d->addr_u ? (x < 0 ? 0 : x >= w ? w - 1 : x) : x & (w - 1);
        y = d->addr_v ? (y < 0 ? 0 : y >= h ? h - 1 : y) : y & (h - 1);
        c = t->px[y * w + x];
        o[0] = c & 255; o[1] = c >> 8 & 255; o[2] = c >> 16 & 255; o[3] = c >> 24;
    }
}

static void sample(const Head *d, f32 s, f32 t, f32 o[4]) {
    const Target *from = d->src ? &tgt[d->src - 1] : 0;
    /* (a target kept at another size than the game's: its own texels) */
    f32 tw = from ? (d->wtex ? (f32)from->w : (f32)(1 << d->tw) * from->w / from->w0) : (f32)tex[d->tex].w, th = from ? (d->wtex == 2 ? (f32)from->h : (f32)(1 << d->th) * from->h / from->h0) : (f32)tex[d->tex].h;
    f32 u = s * tw, v = t * th;
    if (d->shade_u == 1) u = clampf(u, d->ulo + 0.5f, d->uhi + 0.5f);
    if (d->shade_v == 1) v = clampf(v, d->vlo + 0.5f, d->vhi + 0.5f);
    if (!d->linear) { texel(d, (int)floorf(u), (int)floorf(v), o); return; }
    {
        f32 a[4], b[4], c[4], e[4], fx, fy;
        int x, y, i;
        u -= 0.5f; v -= 0.5f;
        x = (int)floorf(u); y = (int)floorf(v);
        fx = u - x; fy = v - y;
        texel(d, x, y, a); texel(d, x + 1, y, b); texel(d, x, y + 1, c); texel(d, x + 1, y + 1, e);
        for (i = 0; i < 4; i++) o[i] = floorf((a[i] * (1 - fx) + b[i] * fx) * (1 - fy) + (c[i] * (1 - fx) + e[i] * fx) * fy + 0.5f);
    }
}

static int atest(u32 f, f32 a, f32 r) {
    switch (f & 7) { case 0: return 0; case 1: return 1; case 2: return a < r; case 3: return a <= r; case 4: return a == r; case 5: return a >= r; case 6: return a > r; }
    return a != r;
}

/* v holds the pixel's values, already straight across the screen where the GS has them so */
static void pixel(const Head *d, int x, int y, f32 z, f32 s, f32 t, f32 q, const f32 col[4], f32 fog) {
    const Shader *k = &d->pipe.sh;
    u8 *p = cur->c + (y * cur->w + x) * 4;
    f32 *zb = cur->z + y * cur->w + x, c[4], cv[4];
    int i;
    if (x == probe_x && y == probe_y && cur->rt == KF3_RT_MAIN)
        printf("    probe: draw's tex %d src %u blend %u/%u%u%u atest %u/%u/%u ztest %u: z %.9g over %.9g, colour %.1f %.1f %.1f %.1f, stq %.4f %.4f %.4f, fog %.1f, there %u %u %u\n", d->tex, d->src, d->pipe.blend, d->pipe.eq, d->pipe.fs, d->pipe.fd,
               k->discard, k->atst, d->u.aref, d->pipe.ztest, z, *zb, col[0], col[1], col[2], col[3], s, t, q, fog, p[0], p[1], p[2]);
    if (d->pipe.ztest == 2 && !(z >= *zb)) return;
    if (d->pipe.ztest == 3 && !(z > *zb)) return;
    if (d->pipe.ztest == 0) return;
    for (i = 0; i < 4; i++) cv[i] = floorf(clampf(col[i], 0, 255) + 0.5f);
    if (k->tex) {
        f32 e[4];
        sample(d, k->fst ? s : s / q, k->fst ? t : t / q, e);
        if (k->texa) e[3] = d->u.aem && e[0] + e[1] + e[2] == 0 ? 0 : (f32)d->u.ta0;
        for (i = 0; i < 3; i++) {
            c[i] = (k->tfx & 3) == 1 ? e[i] : floorf(e[i] * cv[i] / 128) + ((k->tfx & 3) >= 2 ? cv[3] : 0);
            c[i] = c[i] > 255 ? 255 : c[i];
        }
        c[3] = !k->tcc ? cv[3] : (k->tfx & 3) == 0 ? floorf(e[3] * cv[3] / 128) : (k->tfx & 3) == 2 ? e[3] + cv[3] : e[3];
        if (c[3] > 255) c[3] = 255;
    } else memcpy(c, cv, sizeof c);
    if (k->fog) {
        f32 f = floorf(clampf(fog, 0, 255) + 0.5f);
        for (i = 0; i < 3; i++) c[i] = floorf((c[i] * f + (255 - f) * (d->u.fogcol >> (8 * i) & 255)) / 256);
    }
    if (k->discard && atest(k->atst, c[3], (f32)d->u.aref) == (k->discard == 2)) return;
    if (d->pipe.blend || k->fetch == 1) {
        /* the pre-scaled source, then the GPU's equation (blend.h) */
        f32 src[3], A = c[3] > 128 ? 128 : c[3], pa = (f32)k->pre_a - 2, pd = (f32)k->pre_d - 2, C = k->csel == 2 ? (f32)d->u.fix : c[3];
        static const char *const none = "";
        (void)none;
        if (k->fetch == 1) {
            f32 cd[4] = { p[0], p[1], p[2], p[3] }, cc = (k->fabcd >> 4 & 3) == 0 ? c[3] : (k->fabcd >> 4 & 3) == 1 ? (k->fpsm == 1 ? 128 : cd[3]) : (f32)d->u.fix;
            for (i = 0; i < 3; i++) {
                f32 pick[4] = { c[i], cd[i], 0, 0 };
                src[i] = clampf(floorf((pick[k->fabcd & 3] - pick[k->fabcd >> 2 & 3]) * cc / 128) + pick[k->fabcd >> 6 & 3], 0, 255);
            }
        } else
            for (i = 0; i < 3; i++) {
                f32 v = pa * c[i] * C / 128, f[2];
                int j;
                v = k->pre_floor == 1 ? floorf(v) : k->pre_floor == 2 ? ceilf(v) : v;
                v = clampf(pa ? v + pd * c[i] : pd * c[i], 0, 255);
                for (j = 0; j < 2; j++) {
                    u8 m = j ? d->pipe.fd : d->pipe.fs;
                    f32 ad = p[3] > 128 ? 128 : p[3];
                    f[j] = m == 0 ? 0 : m == 1 ? 1 : m == 2 ? A / 128 : m == 3 ? 1 - A / 128 : m == 4 ? ad / 128 : 1 - ad / 128;
                }
                v = d->pipe.eq == 0 ? v * f[0] + p[i] * f[1] : d->pipe.eq == 1 ? v * f[0] - p[i] * f[1] : p[i] * f[1] - v * f[0];
                src[i] = clampf(floorf(v + 0.5f), 0, 255);
            }
        memcpy(c, src, sizeof src);
    }
    for (i = 0; i < 4; i++)
        if (d->pipe.mask >> i & 1) p[i] = (u8)c[i];
    if (d->pipe.zwrite) *zb = z;
    n_px++;
}

static void tri(const Head *d, const V *a, const V *b, const V *c, int nat) {
    V v[3] = { *a, *b, *c };
    double sx[3], sy[3], sz[3], iw[3], area; /* (a corner cut near the eye lies far off) */
    int i, x, y, x0, x1, y0, y1;
    f32 kx = (f32)cur->w / cur->w0, ky = (f32)cur->h / cur->h0;
    for (i = 0; i < 3; i++) {
        iw[i] = 1 / v[i].w;
        sx[i] = nat ? (v[i].x * iw[i] + 1) * 0.5f * cur->w : v[i].x * kx;
        sy[i] = nat ? (v[i].y * iw[i] + 1) * 0.5f * cur->h : v[i].y * ky;
        sz[i] = v[i].z * iw[i];
    }
    area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (area == 0 || area != area) return;
    if (nat && d->cull == 1 && area < 0) return; /* CCW with y down */
    if (nat && d->cull == 2 && area > 0) return;
    x0 = (int)fmax(-4, floor(fmin(sx[0], fmin(sx[1], sx[2])))); x1 = (int)fmin(9999, ceil(fmax(sx[0], fmax(sx[1], sx[2]))));
    y0 = (int)fmax(-4, floor(fmin(sy[0], fmin(sy[1], sy[2])))); y1 = (int)fmin(9999, ceil(fmax(sy[0], fmax(sy[1], sy[2]))));
    if (x0 < (int)(d->sx0 * kx)) x0 = (int)(d->sx0 * kx);
    if (y0 < (int)(d->sy0 * ky)) y0 = (int)(d->sy0 * ky);
    if (x1 > (int)(d->sx1 * kx)) x1 = (int)(d->sx1 * kx);
    if (y1 > (int)(d->sy1 * ky)) y1 = (int)(d->sy1 * ky);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)cur->w) x1 = (int)cur->w;
    if (y1 > (int)cur->h) y1 = (int)cur->h;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            double px = x + 0.5, py = y + 0.5, e[3], w[3], sum;
            f32 col[4];
            int in = 1;
            for (i = 0; i < 3 && in; i++) {
                int j = (i + 1) % 3, k = (i + 2) % 3;
                double dx = sx[k] - sx[j], dy = sy[k] - sy[j];
                e[i] = (dx * (py - sy[j]) - dy * (px - sx[j])) / area;
                if (e[i] < 0 || (e[i] == 0 && !((area > 0 ? -dy : dy) > 0 || (dy == 0 && (area > 0 ? dx : -dx) > 0)))) in = 0;
            }
            if (!in) continue;
            sum = e[0] * iw[0] + e[1] * iw[1] + e[2] * iw[2];
            for (i = 0; i < 3; i++) w[i] = nat ? e[i] * iw[i] / sum : e[i]; /* s, t, q with perspective in a native draw */
            col[0] = e[0] * v[0].r + e[1] * v[1].r + e[2] * v[2].r;
            col[1] = e[0] * v[0].g + e[1] * v[1].g + e[2] * v[2].g;
            col[2] = e[0] * v[0].b + e[1] * v[1].b + e[2] * v[2].b;
            col[3] = e[0] * v[0].a + e[1] * v[1].a + e[2] * v[2].a;
            pixel(d, x, y, e[0] * sz[0] + e[1] * sz[1] + e[2] * sz[2], w[0] * v[0].s + w[1] * v[1].s + w[2] * v[2].s,
                  w[0] * v[0].t + w[1] * v[1].t + w[2] * v[2].t, w[0] * v[0].q + w[1] * v[1].q + w[2] * v[2].q, col,
                  e[0] * v[0].f + e[1] * v[1].f + e[2] * v[2].f);
        }
}

static V mix(const V *a, const V *b, f32 t) {
    V o;
    int i;
    for (i = 0; i < 12; i++) ((f32 *)&o)[i] = ((const f32 *)a)[i] + (((const f32 *)b)[i] - ((const f32 *)a)[i]) * t;
    return o;
}

/* clipped where w or z falls below 0, as a GPU does */
static void clip_tri(const Head *d, const V *t) {
    V a[8], b[8];
    int n = 3, m, i, pass;
    const f32 eps = fmaxf(1e-3f, 1e-4f * (fabsf(t[0].w) + fabsf(t[1].w) + fabsf(t[2].w))); /* (a sky is 50,000 across: nearer than this a float knows no place) */
    memcpy(a, t, 3 * sizeof *t);
    for (pass = 0; pass < 2; pass++) {
        for (m = i = 0; i < n; i++) {
            const V *p = &a[i], *q = &a[(i + 1) % n];
            f32 dp = pass ? p->z : p->w - eps, dq = pass ? q->z : q->w - eps;
            if (dp >= 0) b[m++] = *p;
            if ((dp >= 0) != (dq >= 0)) b[m++] = mix(p, q, dp / (dp - dq));
        }
        n = m;
        memcpy(a, b, sizeof a);
    }
    for (i = 2; i < n; i++) tri(d, &a[0], &a[i - 1], &a[i], 1);
}

static int narrow; /* chipview.c -24: the corners as the 3DS's chip works them out, every step on 16 bits */
static f32 f24(f32 v) { u32 b; if (!narrow) return v; memcpy(&b, &v, 4); b &= ~127u; memcpy(&v, &b, 4); return v; }
static f32 row(const f32 *m, u32 i, const f32 *p) {
    f32 s;
    if (!narrow) return m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3] * p[3];
    s = f24(f24(m[i * 4]) * f24(p[0]));
    s = f24(s + f24(f24(m[i * 4 + 1]) * f24(p[1])));
    s = f24(s + f24(f24(m[i * 4 + 2]) * f24(p[2])));
    return f24(s + f24(f24(m[i * 4 + 3]) * f24(p[3])));
}

static void draw(const u8 *at) {
    Head d;
    const f32 *m;
    const u8 *vb;
    int nat, skin;
    u32 i, j, per;
    memcpy(&d, at, sizeof d);
    m = (const f32 *)(at + sizeof d);
    vb = at + sizeof d + d.nmat * 64;
    nat = d.nmat != 0;
    skin = d.stride == 52;
    if (!cur || d.pipe.sh.setup || d.stencil > 1 || (d.pipe.sh.tex && !d.src && d.tex < 0)) return;
    if (d.pipe.sh.tex && d.src && &tgt[d.src - 1] == cur) return; /* the target it draws into: not drawn, as host/vita/gxm.c */
    per = d.cls == 1 ? 1 : d.cls == 2 ? 2 : 3;
    for (i = 0; i + per <= d.nv; i += per) {
        V v[3];
        for (j = 0; j < per; j++) {
            const u8 *p = vb + (i + j) * d.stride;
            const f32 *f = (const f32 *)p, *st = f + (skin ? 4 : 3);
            const u8 *c = p + (skin ? 28 : 24);
            memset(&v[j], 0, sizeof v[j]);
            v[j].x = f[0]; v[j].y = f[1]; v[j].z = f[2]; v[j].w = 1;
            v[j].s = st[0]; v[j].t = st[1]; v[j].q = st[2];
            v[j].r = c[0]; v[j].g = c[1]; v[j].b = c[2]; v[j].a = c[3]; v[j].f = c[4];
            if (nat) {
                f32 q[4] = { f[0], f[1], f[2], skin ? f[3] : 1 }, o[4];
                u32 mi = c[5] & 63, k;
                for (k = 0; k < 4; k++) o[k] = row(m, mi * 4 + k, q);
                if (skin)
                    for (k = 0; k < 4; k++) o[k] += row(m, (u32)(c[6] & 63) * 4 + k, (const f32 *)(p + 36));
                if (!(c[5] & 0x80)) o[2] = clampf(o[2], 0, o[3]);
                v[j].x = o[0]; v[j].y = o[1]; v[j].z = o[2]; v[j].w = o[3];
            }
        }
        if (per < 3) continue;
        if (nat) clip_tri(&d, v);
        else tri(&d, &v[0], &v[1], &v[2], 0);
    }
}

int main(int argc, char **argv) {
    FILE *f = argc > 2 ? fopen(argv[1], "rb") : 0;
    int list = 0, a;
    static const char *const rts[] = { "display", "zcolor", "movie", "main", "slot", "offscreen", "clut", "other" };
    long n;
    u8 *b, *p;
    u32 nd = 0, i, sc = 0;
    if (!f) { fprintf(stderr, "frameview FRAME.kf3 OUT_PREFIX [-l]\n"); return 2; }
    for (a = 3; a < argc; a++)
        if (!strcmp(argv[a], "-l")) list = 1;
        else if (sscanf(argv[a], "%ux%u", &main_w, &main_h) != 2) return 2;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    b = malloc((size_t)n + 16);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) return 1;
    for (p = b; p + 8 <= b + n; p += 8 + *(u32 *)(p + 4)) {
        const u32 *w = (const u32 *)(p + 8);
        if (!memcmp(p, "SCEN", 4)) {
            u32 nw = w[1] == KF3_RT_MAIN && main_w ? main_w : w[2], nh = w[1] == KF3_RT_MAIN && main_w ? main_h : w[3];
            cur = &tgt[w[0] & 31];
            cur->w0 = w[2]; cur->h0 = w[3];
            if (!cur->c || cur->w != nw || cur->h != nh) {
                free(cur->c); free(cur->z);
                cur->w = nw; cur->h = nh; cur->rt = w[1];
                cur->c = calloc(cur->w * cur->h, 4);
                cur->z = calloc(cur->w * cur->h, 4);
            }
            if (!w[6]) memset(cur->z, 0, cur->w * cur->h * 4);
            cur->used = 1;
            if (list) printf("SCENE %u target %u (%s) %u x %u depth %u load %u dload %u cleared %u fbp %x\n", sc, w[0], rts[w[1] & 7], w[2], w[3], w[4], w[5], w[6], w[7], w[8]);
            sc++;
        } else if (!memcmp(p, "TEXR", 4)) {
            tex[w[0]].w = w[1]; tex[w[0]].h = w[2]; tex[w[0]].texa = w[3]; tex[w[0]].px = w + 4;
        } else if (!memcmp(p, "XFER", 4)) {
            if (list) printf("  copy or upload %u: to %u from %u at %u,%u %u x %u\n", w[0], w[1], w[2], w[3], w[4], w[5], w[6]);
        } else if (!memcmp(p, "DRAW", 4)) {
            Head d;
            n_px = 0;
            draw(p + 8);
            memcpy(&d, p + 8, sizeof d);
            if (list)
                printf("  %4u: %5u verts, vert %2u, %2u mats, cull %u | tex %d %ux%u src %u tfx %u tcc %u texa %u fst %u lin %u clamp %u%u/%u%u | "
                       "blend %u eq %u %u %u pre %d %d c%u fix %u fetch %u mask %x | z %u%s | atest %u/%u/%u | fog %u %06x | stencil %u | sc %d,%d-%d,%d | %u px\n",
                       nd, d.nv, d.vert, d.nmat, d.cull, d.tex, d.tex >= 0 ? tex[d.tex].w : 0, d.tex >= 0 ? tex[d.tex].h : 0, d.src, d.pipe.sh.tfx, d.pipe.sh.tcc,
                       d.pipe.sh.texa, d.pipe.sh.fst, d.linear, d.addr_u, d.addr_v, d.shade_u, d.shade_v, d.pipe.blend, d.pipe.eq, d.pipe.fs, d.pipe.fd,
                       d.pipe.sh.pre_a - 2, d.pipe.sh.pre_d - 2, d.pipe.sh.csel, d.u.fix, d.pipe.sh.fetch, d.pipe.mask, d.pipe.ztest, d.pipe.zwrite ? "w" : "-",
                       d.pipe.sh.discard, d.pipe.sh.atst, d.u.aref, d.pipe.sh.fog, d.u.fogcol, d.stencil, d.sx0, d.sy0, d.sx1, d.sy1, n_px);
            nd++;
        }
    }
    for (i = 0; i < 32; i++)
        if (tgt[i].used) {
            char name[600];
            u32 j;
            snprintf(name, sizeof name, "%s_%02u_%s.ppm", argv[2], i, rts[tgt[i].rt & 7]);
            f = fopen(name, "wb");
            fprintf(f, "P6\n%u %u\n255\n", tgt[i].w, tgt[i].h);
            for (j = 0; j < tgt[i].w * tgt[i].h; j++) fwrite(tgt[i].c + j * 4, 1, 3, f);
            fclose(f);
        }
    printf("%u draws, %u scenes\n", nd, sc);
    return 0;
}
