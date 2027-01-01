/* Draws in software a picture the running 3DS build recorded (KH1_N3DS_CHIPDUMP=vblank: chip_NNNNN.bin, host/n3ds/draw.c dump): what the port asks of the chip,
 * by the GS's own steps on 8-bit values (frameview.c), to compare with what the chip or the emulator made of it.
 *
 *   cc -O2 -w -o chipview tools/n3ds/chipview.c -lm
 *   chipview CHIP.bin OUT_PREFIX [-l] [-u N] [-p X,Y]     OUT_PREFIX_NN_main.ppm and one of each other target; -l lists the draws; -u N stops after draw N; -p names every
 *                                              layer over a pixel
 *
 * The map pieces' fog and scroll (map.v.pica) are worked out here in float.  The effects' meshes (mesh.v.pica) are not drawn: record with
 * KH1_N3DS_MESHES=0, which has the game's core make their corners. */
#define main frameview_main
#include "frameview.c"
#undef main
typedef struct { u32 w, h, fmt, texa; const u8 *px; } Src;
static Src srcs[4096];
static const u32 *pals[4096];
static struct { u32 *px; int id, pal; } made[4096];
static int nmade;
static const u32 *colours(int id, int pal) {
    const Src *s = &srcs[id];
    u32 stride = (s->w + 7) & ~7u, x, y, *o;
    int i, idx = s->fmt == 3 || s->fmt == 4;
    if (!idx) pal = -1;
    for (i = 0; i < nmade; i++) if (made[i].id == id && made[i].pal == pal) return made[i].px;
    if (nmade == 4096 || !s->px || (idx && (pal < 0 || !pals[pal]))) return 0;
    o = malloc(s->w * s->h * 4);
    for (y = 0; y < s->h; y++) for (x = 0; x < s->w; x++) {
        u32 c;
        if (s->fmt == 1) c = ((const u32 *)s->px)[y * stride + x];
        else if (s->fmt == 2) { u32 p = ((const u16 *)s->px)[y * stride + x]; c = (p & 31) << 3 | (p >> 5 & 31) << 11 | (p >> 10 & 31) << 19 | (p >> 15 ? 128u << 24 : 0); }
        else if (s->fmt == 3) c = pals[pal][s->px[y * stride + x]];
        else { u8 b = s->px[y * (stride / 2) + x / 2]; c = pals[pal][x & 1 ? b >> 4 : b & 15]; }
        o[y * s->w + x] = c;
    }
    made[nmade].px = o; made[nmade].id = id; made[nmade].pal = pal;
    return made[nmade++].px;
}
static u32 nodraw[8]; /* no texture, meshes, a form not known */
static void one(const u8 *at, int indexed) {
    Head d;
    const u32 *w;
    const f32 *m;
    const u8 *vb;
    const u16 *ix;
    u32 i, j, map;
    memcpy(&d, at, sizeof d);
    w = (const u32 *)(at + sizeof d);
    m = (const f32 *)(w + 7);
    vb = (const u8 *)m + w[2] * 64;
    ix = (const u16 *)(vb + w[5] * d.stride);
    if (d.stride != 32 && d.stride != 52 && d.stride != 88 && d.stride != 104) { nodraw[1]++; return; }
    if (!cur || d.pipe.sh.setup || d.stencil > 1) { nodraw[2]++; return; }
    if (d.pipe.sh.tex && d.src && &tgt[d.src - 1] == cur) return;
    if (d.pipe.sh.tex && !d.src) {
        const u32 *px = d.tex >= 0 && d.tex < 1024 ? colours(d.tex, (int)w[0]) : 0;
        if (!px) { nodraw[0]++; return; }
        tex[d.tex].w = srcs[d.tex].w; tex[d.tex].h = srcs[d.tex].h; tex[d.tex].texa = srcs[d.tex].texa; tex[d.tex].px = px;
    }
    map = d.vert >= 35 && d.vert < 42;
    for (i = 0; i + 3 <= d.nv; i += 3) {
        V v[3];
        for (j = 0; j < 3; j++) {
            const u32 bent = d.stride != 32;
            const u8 *p = vb + d.stride * (indexed ? ix[i + j] : i + j), *c = p + (bent ? 28 : 24);
            const f32 *f = (const f32 *)p;
            memset(&v[j], 0, sizeof v[j]);
            v[j].x = f[0]; v[j].y = f[1]; v[j].z = f[2]; v[j].w = 1;
            { const f32 *st = f + (bent ? 4 : 3); v[j].s = st[0]; v[j].t = st[1]; v[j].q = st[2]; }
            v[j].r = c[0]; v[j].g = c[1]; v[j].b = c[2]; v[j].a = c[3]; v[j].f = c[4];
            if (w[3]) { v[j].r = w[4] & 255; v[j].g = w[4] >> 8 & 255; v[j].b = w[4] >> 16 & 255; v[j].a = w[4] >> 24; v[j].f = w[3] & 255; }
            if (d.nmat) {
                f32 q[4] = { f[0], f[1], f[2], bent ? f[3] : 1 }, o[4];
                const u8 mi = !bent && !map && c[7] == 0xC5 ? c[6] : c[5]; /* (renumbered in place as it was drawn: gpu.c cut_there) */
                u32 at_ = ((mi & 63) - w[1]) * 4, k;
                for (k = 0; k < 4; k++) o[k] = row(m, at_ + k, q);
                if (bent) { /* (vertex.h KH1GpuVertSk, Sk4, Sk5: up to four bones more, each with its number) */
                    const u8 num[4] = { c[6], c[7], p[84], p[85] };
                    const u32 where[4] = { 36, 52, 68, 88 }, n = d.stride == 52 ? 1 : d.stride == 88 ? 3 : 4;
                    u32 b_;
                    for (b_ = 0; b_ < n; b_++) { const f32 *e = (const f32 *)(p + where[b_]); if (e[3] != 0) for (k = 0; k < 4; k++) o[k] += row(m, ((num[b_] & 63) - w[1]) * 4 + k, e); }
                }
                if (map) {
                    const f32 *r = m + at_ * 4;
                    f32 F = r[16] + r[17] / (o[3] > 1e-6f ? o[3] : 1e-6f);
                    v[j].f = floorf(clampf(F, 0, 255));
                    v[j].s += r[(5 + c[6]) * 4]; v[j].t += r[(5 + c[6]) * 4 + 1];
                    if (r[23 * 4] == 1) { v[j].r = floorf(v[j].r * r[88]); v[j].g = floorf(v[j].g * r[89]); v[j].b = floorf(v[j].b * r[90]); v[j].a = floorf(v[j].a * r[91]); }
                } else if (!(mi & 0x80)) o[2] = clampf(o[2], 0, o[3]);
                v[j].x = o[0]; v[j].y = o[1]; v[j].z = o[2]; v[j].w = o[3];
            }
        }
        if (d.nmat) clip_tri(&d, v);
        else tri(&d, &v[0], &v[1], &v[2], 0);
    }
}
static void copy(const u32 *a) {
    const f32 *g = (const f32 *)a;
    Target *t = &tgt[a[0] & 31], *s = &tgt[a[5] & 31];
    f32 tx = (f32)t->w / t->w0, ty = (f32)t->h / t->h0, qx = (f32)s->w / s->w0, qy = (f32)s->h / s->h0;
    int x, y, k;
    if (!t->c || !s->c) return;
    for (y = (int)(g[2] * ty); y < (int)((g[2] + g[4]) * ty) && y < (int)t->h; y++) for (x = (int)(g[1] * tx); x < (int)((g[1] + g[3]) * tx) && x < (int)t->w; x++) {
        int u = (int)(((x + 0.5f) / tx - g[1] + g[6]) * qx), v = (int)(((y + 0.5f) / ty - g[2] + g[7]) * qy);
        if (x < 0 || y < 0 || u < 0 || v < 0 || u >= (int)s->w || v >= (int)s->h) continue;
        for (k = 0; k < 4; k++) t->c[(y * t->w + x) * 4 + k] = s->c[(v * s->w + u) * 4 + k];
    }
}
int main(int argc, char **argv) {
    static const char *const rts[] = { "display", "zcolor", "movie", "main", "slot", "offscreen", "clut", "other" };
    FILE *f = argc > 2 ? fopen(argv[1], "rb") : 0;
    u32 h[2], i, j, nd = 0, until = ~0u;
    int list = 0, a;
    char magic[4];
    if (!f || fread(magic, 1, 4, f) != 4 || memcmp(magic, "CHP1", 4)) { fprintf(stderr, "chipview CHIP.bin OUT_PREFIX [-l] [-u N]\n"); return 2; }
    for (a = 3; a < argc; a++) if (!strcmp(argv[a], "-l")) list = 1; else if (!strcmp(argv[a], "-24")) narrow = 1; else if (!strcmp(argv[a], "-u") && a + 1 < argc) until = (u32)atoi(argv[++a]); else if (!strcmp(argv[a], "-p") && a + 1 < argc) sscanf(argv[++a], "%d,%d", &probe_x, &probe_y);
    while (fread(h, 4, 2, f) == 2) {
        u8 *b = malloc(h[1] + 8);
        u32 *w = (u32 *)b;
        if (fread(b, 1, (h[1] + 3) & ~3u, f) < h[1]) break;
        if (h[0] == 1 && w[0] < 4096) { srcs[w[0]] = (Src){ w[1], w[2], w[3], w[4], b + 20 }; for (i = 0; i < (u32)nmade; i++) if (made[i].id == (int)w[0]) made[i].id = -1; }
        else if (h[0] == 2 && w[0] < 4096) { pals[w[0]] = w + 1; for (i = 0; i < (u32)nmade; i++) if (made[i].pal == (int)w[0]) made[i].id = -1; }
        else if (h[0] == 3) {
            u32 main_ = w[1] == KF3_RT_MAIN, nw = main_ ? 400 : w[2], nh = main_ ? 240 : w[3];
            if (w[1] == KF3_RT_DISPLAY) { cur = 0; tgt[w[0] & 31].rt = 0; continue; }
            cur = &tgt[w[0] & 31];
            if (!cur->c || cur->w != nw || cur->h != nh) { free(cur->c); free(cur->z); cur->c = calloc(nw * nh, 4); cur->z = calloc(nw * nh, 4); }
            else if (w[4] || w[1] == KF3_RT_SLOT) { memset(cur->c, 0, nw * nh * 4); memset(cur->z, 0, nw * nh * 4); }
            cur->w = nw; cur->h = nh; cur->w0 = w[2]; cur->h0 = w[3]; cur->rt = w[1]; cur->used = 1;
            if (list) printf("TARGET %u (%s) %u x %u clear %u\n", w[0], rts[w[1] & 7], w[2], w[3], w[4]);
        } else if (h[0] == 4 || h[0] == 5) {
            Head d;
            memcpy(&d, b, sizeof d);
            n_px = 0;
            if (nd <= until) one(b, h[0] == 5);
            if (list) printf("  %4u: %5u corners, form %2u, %2u mats, cull %u | tex %d %ux%u f%u src %u tfx %u tcc %u texa %u lin %u clamp %u%u/%u%u | blend %u eq %u %u %u pre %d %d c%u fix %u fetch %u mask %x | z %u%s | atest %u/%u/%u | fog %u %06x by %x %08x | %u px\n",
                             nd, d.nv, d.vert, d.nmat, d.cull, d.tex, d.tex >= 0 ? srcs[d.tex].w : 0, d.tex >= 0 ? srcs[d.tex].h : 0, d.tex >= 0 ? srcs[d.tex].fmt : 0, d.src, d.pipe.sh.tfx, d.pipe.sh.tcc,
                             d.pipe.sh.texa, d.linear, d.addr_u, d.addr_v, d.shade_u, d.shade_v, d.pipe.blend, d.pipe.eq, d.pipe.fs, d.pipe.fd, d.pipe.sh.pre_a - 2, d.pipe.sh.pre_d - 2, d.pipe.sh.csel, d.u.fix,
                             d.pipe.sh.fetch, d.pipe.mask, d.pipe.ztest, d.pipe.zwrite ? "w" : "-", d.pipe.sh.discard, d.pipe.sh.atst, d.u.aref, d.pipe.sh.fog, d.u.fogcol,
                             ((u32 *)(b + sizeof d))[3], ((u32 *)(b + sizeof d))[4], n_px);
            nd++;
        } else if (h[0] == 6) copy(w);
    }
    for (i = 0; i < 32; i++) if (tgt[i].used) {
        char name[600];
        snprintf(name, sizeof name, "%s_%02u_%s.ppm", argv[2], i, rts[tgt[i].rt & 7]);
        f = fopen(name, "wb");
        fprintf(f, "P6\n%u %u\n255\n", tgt[i].w, tgt[i].h);
        for (j = 0; j < tgt[i].w * tgt[i].h; j++) fwrite(tgt[i].c + j * 4, 1, 3, f);
        fclose(f);
    }
    printf("%u draws; not drawn: %u without a texture, %u meshes, %u set-ups\n", nd, nodraw[0], nodraw[1], nodraw[2]);
    return 0;
}
