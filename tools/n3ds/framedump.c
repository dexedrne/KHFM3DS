/* One frame's finished drawing commands, written to a file (a development tool: linked into the ARM test build only).
 *
 * The runner hands every frame to kh1_pipes_frame_hook as a list of draws (include/platform/cmdbuf.h).  This keeps the
 * textures and palettes as they are uploaded and, for the frames asked for, writes everything a renderer needs to draw
 * them again with no game running: tools/n3ds/frameview.c draws the file on a PC, host/n3ds/viewer on the console.
 *
 *   KH1_FDUMP=FRAME[,FRAME...]:DIR     with KH1_HOST_TRACE=5 (the recorder's switch)
 *
 * The file is disc data.  It stays on the player's own computer, as the disc does.
 *
 * A file is records of (tag, bytes, payload), all words little-endian:
 *   SCEN  a render target begins: 12 words (below)
 *   TEXR  a texture: id, w, h, texa, then w x h RGBA8 texels, palette applied, alpha as the GS has it (0x80 is 1.0)
 *   DRAW  DrawHead, nmat x 16 floats (rows), nv vertices of `stride` bytes
 *   XFER  a copy or an upload into a target (kind, destination, source, x, y, w, h): counted, not drawn yet
 *   ENDF  the end */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common.h"
#include "gsmem.h"
#include "platform/cmdbuf.h"
#include "platform/gxmrec.h"
#include "platform/natdraw.h"
#include "platform/palcache.h"
#include "platform/texcache.h"
#include "platform/texfmt.h"

extern void (*kh1_pipes_frame_hook)(const KH1CmdRec *r);
const u32 *kh1_pipes_frame_texels(s32 slot);
const u32 *kh1_pipes_frame_pal(s32 slot);
unsigned long kh1_host_frame(void);
extern int kh1_framedump_on;

typedef struct {
    u32 lo, hi, w, h, psm;
    u32 *px; /* the stored texels: a colour, or an index into a palette */
} Tex;

typedef struct {
    s32 tex;                /* a TEXR id, -1 none */
    u8 src;                 /* 1 + the target it samples instead, 0 none */
    u8 tw, th, pad0;        /* then: the size its coordinates are normalised by, as powers of 2 */
    u8 addr_u, addr_v, linear, wtex;
    u8 shade_u, shade_v, cls, stencil;
    u16 ulo, uhi, vlo, vhi; /* the sampler's region */
    s16 sx0, sy0, sx1, sy1; /* the scissor */
    KH1PipeKey pipe;
    u8 pad[(4 - sizeof(KH1PipeKey) % 4) % 4];
    KH1DrawUniforms u;
    u32 vert, cull, nmat, nv, stride;
} DrawHead;

static Tex tex[KH1_TEXCACHE_SLOTS];
static u32 pal[KH1_PALCACHE_SLOTS][256];
static KH1GxmRec rec;
static u32 want[64], nwant;
static const char *dir;
static FILE *out;
static struct { u32 h1, h2, w, h; } seen[1024];
static u32 nseen, n_draw, n_tri, n_noread, n_notex, n_xfer, texels;

static void put(const char *tag, const void *a, u32 na, const void *b, u32 nb, const void *c, u32 nc) {
    u32 n = na + nb + nc;
    fwrite(tag, 1, 4, out);
    fwrite(&n, 4, 1, out);
    if (na) fwrite(a, 1, na, out);
    if (nb) fwrite(b, 1, nb, out);
    if (nc) fwrite(c, 1, nc, out);
}

/* the texture with its palette applied: written once, by content */
static s32 texture(const u32 *px, u32 w, u32 h, u32 psm, const u32 *p) {
    static u32 buf[1024 * 1024];
    u32 fmt = kh1_texfmt_of(psm), i, n = w * h, h1 = 2166136261u, h2 = 5381, head[4];
    if (n > 1024 * 1024) return -1;
    for (i = 0; i < n; i++) {
        u32 t = px[i];
        if (fmt == KH1_TEXFMT_P8 || fmt == KH1_TEXFMT_P4) {
            if (!p) return -1;
            t = p[t & (fmt == KH1_TEXFMT_P8 ? 255 : 15)];
        }
        buf[i] = t;
        h1 = (h1 ^ t) * 16777619u;
        h2 = h2 * 33 + t;
    }
    for (i = 0; i < nseen; i++)
        if (seen[i].h1 == h1 && seen[i].h2 == h2 && seen[i].w == w && seen[i].h == h) return (s32)i;
    if (nseen == 1024) return -1;
    seen[nseen].h1 = h1; seen[nseen].h2 = h2; seen[nseen].w = w; seen[nseen].h = h;
    head[0] = nseen; head[1] = w; head[2] = h; head[3] = (u32)kh1_texfmt_texa(psm);
    put("TEXR", head, sizeof head, buf, n * 4, 0, 0);
    texels += n;
    return (s32)nseen++;
}

static void keep(s32 slot, u32 lo, u32 hi) {
    const u32 *t = kh1_pipes_frame_texels(slot);
    u32 w = 1u << (lo >> 26 & 15), h = 1u << ((lo >> 30 | hi << 2) & 15);
    if (!t || slot < 0) return;
    if (tex[slot].w * tex[slot].h != w * h) {
        free(tex[slot].px);
        tex[slot].px = malloc(w * h * 4);
    }
    tex[slot].lo = lo; tex[slot].hi = hi; tex[slot].w = w; tex[slot].h = h; tex[slot].psm = lo >> 20 & 63;
    if (tex[slot].px) memcpy(tex[slot].px, t, w * h * 4);
    else tex[slot].w = 0;
}

unsigned long kh1_host_frame(void);
static void hook(const KH1CmdRec *r) {
    const u8 *ub = r->uring.base + r->uring.cur * r->uring.slot;
    const u8 *vb = r->vring.base + r->vring.cur * r->vring.slot;
    static unsigned long last;
    unsigned long f = kh1_host_frame();
    u32 i, on = 0, scen[12] = { 0 }, scene = 0;
    DrawHead d;
    kh1_gxm_frame(&rec, r);
    for (i = 0; i < nwant; i++)
        if (want[i] && f >= want[i] && f != last && rec.n) { on = want[i]; want[i] = 0; break; }
    if (on) {
        char name[512];
        snprintf(name, sizeof name, "%s/frame_%05u.kf3", dir, on);
        out = fopen(name, "wb");
        if (!out) { printf("framedump: cannot write %s\n", name); on = 0; }
        nseen = n_draw = n_tri = n_noread = n_notex = n_xfer = texels = 0;
        last = f;
    }
    memset(&d, 0, sizeof d);
    d.tex = -1;
    for (i = 0; i < rec.n; i++) {
        const KH1GxmCall *c = &rec.call[i];
        const KH1Cmd *k = c->cmd < r->ncmd ? &r->cmd[c->cmd] : 0;
        if (c->op == KH1_GXM_TEX_UPLOAD) keep(c->slot, c->tex0_lo, c->tex0_hi);
        if (c->op == KH1_GXM_PAL_FILL && c->slot >= 0 && c->slot < KH1_PALCACHE_SLOTS && kh1_pipes_frame_pal(c->slot))
            memcpy(pal[c->slot], kh1_pipes_frame_pal(c->slot), 1024);
        if (!on) continue;
        switch (c->op) {
        case KH1_GXM_BEGIN_SCENE:
            scen[0] = c->tgt; scen[1] = c->rt; scen[2] = c->w; scen[3] = c->h; scen[4] = c->depth;
            scen[5] = c->load; scen[6] = c->dload; scen[7] = c->cleared; scen[8] = c->fbp; scen[9] = c->fbw;
            scen[10] = c->psm; scen[11] = scene++;
            put("SCEN", scen, sizeof scen, 0, 0, 0, 0);
            d.sx0 = d.sy0 = 0; d.sx1 = (s16)c->w; d.sy1 = (s16)c->h;
            break;
        case KH1_GXM_SET_PROGRAMS:
            if (c->pipe < rec.npipe) d.pipe = rec.pipe[c->pipe];
            d.vert = c->vert;
            break;
        case KH1_GXM_SET_REGION:
            d.sx0 = c->sx0; d.sy0 = c->sy0; d.sx1 = c->sx1; d.sy1 = c->sy1;
            break;
        case KH1_GXM_PAL_READBACK:
            n_noread++;
            break;
        case KH1_GXM_TARGET_UPLOAD:
        case KH1_GXM_BLIT: {
            u32 x[7] = { c->op == KH1_GXM_BLIT, c->tgt, c->src, c->dx, c->dy, c->w, c->h };
            put("XFER", x, sizeof x, 0, 0, 0, 0);
            n_xfer++;
            break;
        }
        case KH1_GXM_SET_TEXTURE: {
            const KH1Sampler *s = k ? &k->d->sampler : 0;
            const Tex *t = c->slot >= 0 && c->slot < KH1_TEXCACHE_SLOTS ? &tex[c->slot] : 0;
            d.tex = -1;
            d.src = c->src;
            d.tw = c->tex0_lo >> 26 & 15;
            d.th = (c->tex0_lo >> 30 | c->tex0_hi << 2) & 15;
            d.wtex = c->wtex;
            if (s) {
                d.addr_u = s->u.addr; d.addr_v = s->v.addr; d.linear = s->linear;
                d.shade_u = s->u.shader; d.shade_v = s->v.shader;
                d.ulo = s->u.lo; d.uhi = s->u.hi; d.vlo = s->v.lo; d.vhi = s->v.hi;
            }
            if (!c->src && t && t->px)
                d.tex = texture(t->px, t->w, t->h, t->psm, c->pslot >= 0 && c->pslot < KH1_PALCACHE_SLOTS ? pal[c->pslot] : 0);
            if (!c->src && d.tex < 0) {
                if (n_notex++ < 6) printf("framedump: no texture for tex0 %08x%08x slot %d palette %d\n", c->tex0_hi, c->tex0_lo, c->slot, c->pslot);
            }
            break;
        }
        case KH1_GXM_DRAW: {
            u32 stride = kh1_vertex_stride(d.vert);
            if (!k || k->xv) { n_notex++; break; }
            d.cls = c->cls; d.stencil = c->stencil; d.cull = c->cull; d.nmat = c->nmat; d.nv = c->nv; d.stride = stride;
            d.u = k->d->u;
            { /* each draw's own (host/n3ds/render.c) */
                const KH1Sampler *s = &k->d->sampler;
                d.addr_u = s->u.addr; d.addr_v = s->v.addr; d.linear = s->linear;
                d.shade_u = s->u.shader; d.shade_v = s->v.shader;
                d.ulo = s->u.lo; d.uhi = s->u.hi; d.vlo = s->v.lo; d.vhi = s->v.hi;
            }
            put("DRAW", &d, sizeof d, ub + c->moff, c->nmat * 64, vb + (size_t)c->v0 * 32, c->nv * stride);
            n_draw++;
            if (c->cls == KH1_PA_TRIANGLES || c->cls > KH1_PA_LINES) n_tri += c->nv / 3;
            break;
        }
        }
    }
    if (on) {
        put("ENDF", 0, 0, 0, 0, 0, 0);
        printf("framedump: frame %u (at %lu): %ld KiB, %u scenes, %u draws, %u triangles, %u textures (%u KiB as RGBA8), %u copies or uploads, "
               "%u palettes read back, %u draws or textures missing\n", on, f, ftell(out) >> 10, scene, n_draw, n_tri, nseen, texels >> 8, n_xfer,
               n_noread, n_notex);
        fclose(out);
        fflush(stdout);
    }
}

__attribute__((constructor)) static void start(void) {
    const char *e = getenv("KH1_FDUMP");
    char *q;
    if (!e || !(dir = strrchr(e, ':'))) return;
    dir++;
    while (nwant < 64 && *e != ':') {
        want[nwant++] = (u32)strtoul(e, &q, 10);
        if (q == e) return;
        e = *q == ',' ? q + 1 : q;
    }
    printf("framedump: %u frames to %s (a draw's head is %u bytes, a pipeline %u)\n", nwant, dir, (u32)sizeof(DrawHead), (u32)sizeof(KH1PipeKey));
    kh1_pipes_frame_hook = hook;
    kh1_framedump_on = 1;
}
