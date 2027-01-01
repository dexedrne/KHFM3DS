/* A scene's pause (the owner, 2026-12-31: as in Kingdom Hearts II): the picture darkened, PAUSE, "Continue" and "Skip Scene", the hand at the one chosen; and
 * the black while a scene is skipped.  src/game/pause.c and pad.c say what is to be seen, this draws it over the finished picture or film (gpu.c gpu_frame_end),
 * on the drawing thread.  The sheet of its parts (tools/n3ds/scenemenu) is in memory only while it is up */
#include "scenemenu_pic.h"
void kh1_title_unpack(const u8 *p, u8 *o, size_t n); /* title.c */
volatile int kh1_sm_on, kh1_sm_at, kh1_sm_can = 1, kh1_sm_black;
static C3D_Tex sm_t;
static int sm_in, sm_dark, sm_idle, sm_n;
static float sm_hand;
static int sm_up_was;
static void sm_part(float x, float y, float w, float h, float u, float v, float tw, float th, bool tex, u32 colour) {
    const float x0 = x / 200.0f - 1.0f, x1 = (x + w) / 200.0f - 1.0f, y0 = y / 120.0f - 1.0f, y1 = (y + h) / 120.0f - 1.0f;
    const float u0 = u / tw, u1 = (u + w) / tw, v0 = 1.0f - v / th, v1 = 1.0f - (v + h) / th;
    static const unsigned char q[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 1 }, { 1, 0 }, { 1, 1 } };
    C3D_TexEnv *e;
    unsigned i;
    if (vn + 6 > VERT_MAX) return;
    for (i = 0; i < 6; i++)
        vb[vn + i] = (Vert){ q[i][0] ? x1 : x0, q[i][1] ? y1 : y0, 0.5f, q[i][0] ? u1 : u0, q[i][1] ? v1 : v0, 1, { 255, 255, 255, 255 }, 0, 0, { 0, 0 } };
    if (tex) C3D_TexBind(0, &sm_t);
    plain_state();
    e = C3D_GetTexEnv(0);
    C3D_TexEnvInit(e);
    C3D_TexEnvSrc(e, C3D_Both, tex ? GPU_TEXTURE0 : GPU_CONSTANT, GPU_CONSTANT, 0);
    C3D_TexEnvFunc(e, C3D_Both, tex ? GPU_MODULATE : GPU_REPLACE);
    C3D_TexEnvColor(e, colour);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO); /* (the sheet's colours have their share already) */
    run(vb, vn, 6);
    vn += 6;
}

/* ---- Kingdom Hearts II's own (the owner's disc; /3ds/kh1/kh2pause.bin, made by tools/n3ds/scenemenu/kh2.py): its layout's data as it lies on the disc, played
 * as its program plays it: sequences of animations, each a group of sprites moved, scaled and coloured between two frames of the screen's 60 a second */
typedef struct { s32 no, l, t, r, b; float us, vs; u32 c[4]; } K2Spr;
typedef struct { s32 l, t, r, b, spr; } K2Part;
typedef struct { s16 at, n; } K2Grp;
typedef struct { u32 fl; s32 grp, f0, f1, x0, x1, y0, y1, px0, px1, py0, py1; float rot[6], s0, s1, sx0, sx1, sy0, sy1, cv[4], bx0, bx1, by0, by1; s16 bxn, byn; u32 blend, c0, c1; } K2Ani;
typedef struct { s16 at, n, once, no; s32 ls, le, light, ty, ts, pad, tx; } K2Seq;
typedef struct { char magic[4]; u32 n[5], at[7]; } K2File;
_Static_assert(sizeof(K2Spr) == 44 && sizeof(K2Part) == 20 && sizeof(K2Ani) == 144 && sizeof(K2Seq) == 36, "as on the disc");
u64 kh1_sm_tick;
const u8 *volatile kh1_k2; /* the file in memory, or none (pad.c) */
static const K2File *k2;
static u64 k2_open, k2_shut;
static float lerp_(float t, float a, float b) { return a + (b - a) * t; }
static void k2_corner(Vert *v, float x, float y, float u, float w, const float *c, const float *m) {
    int k;
    *v = (Vert){ (x - 256.0f) * 0.625f / 200.0f, y / 208.0f - 1.0f, 0.5f, u / 128.0f, 1.0f - w / 128.0f, 1, { 0 }, 0, 0, { 0, 0 } };
    for (k = 0; k < 4; k++) { const float q = c[k] * m[k] * (k < 3 ? 63.75f : 255.0f); v->rgba[k] = (u8)(q < 0 ? 0 : q > 255 ? 255 : q + 0.5f); }
}
/* a quad in the PS2 game's picture, 512 x 416 (at: its corners); from the sheet's l t r b; c: its corners' colours (top left, top right, bottom left, bottom right), 1 the texture's own */
static void k2_quad(const float at[4][2], float l, float t, float r, float b, float c[4][4], const float *m, bool add) {
    C3D_TexEnv *e;
    Vert q[4];
    if (vn + 6 > VERT_MAX) return;
    if (l == r) l = r = l + 0.5f; else if (l < r) { l += 0.5f; r -= 0.5f; } else { l -= 0.5f; r += 0.5f; }
    if (t == b) t = b = t + 0.5f; else if (t < b) { t += 0.5f; b -= 0.5f; } else { t -= 0.5f; b += 0.5f; }
    k2_corner(&q[0], at[0][0], at[0][1], l, t, c[0], m); k2_corner(&q[1], at[1][0], at[1][1], r, t, c[1], m); k2_corner(&q[2], at[2][0], at[2][1], l, b, c[2], m); k2_corner(&q[3], at[3][0], at[3][1], r, b, c[3], m);
    vb[vn] = q[0]; vb[vn + 1] = q[1]; vb[vn + 2] = q[2]; vb[vn + 3] = q[2]; vb[vn + 4] = q[1]; vb[vn + 5] = q[3];
    C3D_TexBind(0, &sm_t);
    plain_state();
    e = C3D_GetTexEnv(0);
    C3D_TexEnvInit(e);
    C3D_TexEnvSrc(e, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
    C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE);
    C3D_TexEnvScale(e, C3D_RGB, GPU_TEVSCALE_4);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, add ? GPU_ONE : GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO);
    run(vb, vn, 6);
    vn += 6;
}
static void k2_col(u32 c, float *o) { int k; for (k = 0; k < 4; k++) o[k] = (float)(c >> 8 * k & 255) / 128.0f; }
static void k2_play(int seq, float frame, float px, float py, float alpha) {
    const u8 *const f = (const u8 *)k2;
    const K2Seq *const q = (const K2Seq *)(const void *)(f + k2->at[4]) + seq;
    const K2Ani *a = (const K2Ani *)(const void *)(f + k2->at[3]) + q->at;
    int i, k, j;
    if ((u32)seq >= k2->n[4]) return;
    if (!q->once) { float end = (float)q->le; if (!q->le) for (i = 0; i < q->n; i++) if ((float)a[i].f1 > end) end = (float)a[i].f1; if (frame >= end) frame = end > (float)q->ls ? (float)q->ls + fmodf(frame - (float)q->ls, end - (float)q->ls) : (float)q->ls; }
    frame = floorf(frame);
    for (i = 0; i < q->n; i++, a++) {
        float d, t, x, y, sx = 1, sy = 1, vx = 0, vy = 0, m[4] = { 1, 1, 1, 1 }, cs = 1, sn = 0;
        const K2Grp *g;
        const K2Part *p;
        if (frame < (float)a->f0 || frame > (float)a->f1) continue;
        d = a->f1 > a->f0 ? (frame - (float)a->f0) / (float)(a->f1 - a->f0) : 0;
        /* straight, or by the animation's own curve: measured in KH2 itself, picture by picture (its PAUSE's band: 1 - (1 - d)^3 for 0 1 1 1) */
        t = a->fl & 1 ? d : 3.0f * (1.0f - d) * (1.0f - d) * d * a->cv[1] + 3.0f * (1.0f - d) * d * d * a->cv[3] + d * d * d;
        x = px + (a->fl & 0x1000 ? (float)a->x0 : lerp_(t, (float)a->x0, (float)a->x1)); y = py + (a->fl & 0x1000 ? (float)a->y0 : lerp_(t, (float)a->y0, (float)a->y1));
        if (!(a->fl & 0x40)) { const float s = lerp_(t, a->s0, a->s1); sx = s * lerp_(t, a->sx0, a->sx1); sy = s * lerp_(t, a->sy0, a->sy1); }
        if (!(a->fl & 0x400)) { float c1[4]; k2_col(a->c0, m); if (!(a->fl & 0x80)) { k2_col(a->c1, c1); for (k = 0; k < 4; k++) m[k] = lerp_(t, m[k], c1[k]); } }
        m[3] *= alpha;
        if (!(a->fl & 0x20)) { const float z = -lerp_(t, a->rot[4], a->rot[5]); cs = cosf(z); sn = sinf(z); }
        if (!(a->fl & 0x4000)) { vx = lerp_(t, (float)a->px0, (float)a->px1); vy = lerp_(t, (float)a->py0, (float)a->py1); }
        if (!(a->fl & 0x10)) { x += sinf(d * (float)a->bxn * 3.14159265f) * lerp_(t, a->bx0, a->bx1); y += sinf(d * (float)a->byn * 3.14159265f) * lerp_(t, a->by0, a->by1); }
        g = (const K2Grp *)(const void *)(f + k2->at[2]) + a->grp;
        p = (const K2Part *)(const void *)(f + k2->at[1]) + g->at;
        for (j = 0; j < g->n; j++, p++) {
            const K2Spr *const s = (const K2Spr *)(const void *)(f + k2->at[0]) + p->spr;
            float c[4][4], at[4][2];
            for (k = 0; k < 4; k++) k2_col(s->c[k], c[k]);
            for (k = 0; k < 4; k++) {
                const float qx = ((float)(k & 1 ? p->r : p->l) + vx) * sx, qy = ((float)(k & 2 ? p->b : p->t) + vy) * sy;
                at[k][0] = x + qx * cs - qy * sn; at[k][1] = y + qx * sn + qy * cs;
            }
            k2_quad(at, (float)s->l, (float)s->t, (float)s->r, (float)s->b, c, m, a->blend == 1);
        }
    }
}
/* the lines' words, already in the screen's own dots (the sheet's rows 64 on) */
static void k2_word(int i, float px, float py, int grey, float alpha) {
    const u32 *const r = (const u32 *)(const void *)((const u8 *)k2 + sizeof(K2File)); /* row in the sheet and width, of either */
    const u32 a = (u32)(alpha * 255.0f + 0.5f), c = a * (u32)grey / 255;
    const float w = (float)r[i * 2 + 1], x = floorf(200.0f + (px - 256.0f) * 0.625f - w * 0.5f + 0.5f), y = floorf(py * 240.0f / 416.0f - 6.0f + 0.5f);
    sm_part(x, y, w, 12, 0, (float)r[i * 2], 128, 128, true, a << 24 | c << 16 | c << 8 | c);
}
/* what KH2's program puts where, in its picture of 512 x 416: in the file too (kh2.py), behind the words */
static const float *k2_where(void) { return (const float *)(const void *)((const u8 *)k2 + sizeof(K2File) + 16); }
#define K2_X k2_where()[0]
#define K2_PAUSE_Y k2_where()[1]
#define K2_LINE_Y k2_where()[2]
#define K2_LINES k2_where()[3]
#define K2_DARK k2_where()[4] /* 0 .. 1 */
#define K2_GLOW_X k2_where()[5]
#define K2_GLOW_Y k2_where()[6]
/* measured in KH2: the dark 4 of its frames after the button, the menu 8; it goes at once, its dark 4 after, and a skipped scene is black 8 after */
#define K2_VEIL 2.0f
#define K2_MENU 6.0f
#define K2_OFF 2.0f
#define K2_CUT 7.0f
static float k2_frames(u64 from) { return (float)(double)(svcGetSystemTick() - from) * (59.94f / (float)SYSCLOCK_ARM11); }
static float k2_glow;
static void k2_draw(void) { /* the menu; at: KH2's own time since it is there */
    const float at = k2_frames(k2_open) - K2_MENU;
    static float was;
    int i;
    if (at < 0) { k2_glow = K2_LINE_Y + K2_LINES * (float)kh1_sm_at; was = 0; return; }
    k2_play(15, at, K2_X, K2_PAUSE_Y, 1);
    for (i = 0; i < 2; i++) {
        const float y = K2_LINE_Y + K2_LINES * (float)i;
        k2_play(kh1_sm_at == i ? 11 : 12, at, K2_X, y, 1);
        k2_word(i, K2_X, y, i && !kh1_sm_can ? 96 : 255, 1);
    }
    { /* the light goes to the line chosen, 13 of 100 of what is left in each of the screen's frames; the hand is there at once */
        const float to = K2_LINE_Y + K2_LINES * (float)kh1_sm_at, n = at - was;
        k2_glow += (to - k2_glow) * (1.0f - powf(0.87f, n > 0 && n < 30 ? n : 1));
        was = at;
        k2_play(at < 16 ? 7 : 8, at < 16 ? at : at - 16, K2_X + K2_GLOW_X, k2_glow + K2_GLOW_Y, 1);
        k2_play(6, at, K2_X, to, 1);
    }
}
static void sm_quad(float x, float y, float w, float h, float u, float v, bool tex, u32 colour) { sm_part(x, y, w, h, u, v, 256, 128, tex, colour); }
static u32 sm_c(int k, int grey) { const u32 a = (u32)(k * 255 / 16), c = a * (u32)grey / 255; return a << 24 | c << 16 | c << 8 | c; }
static bool sm_hides(void) { return kh1_sm_on || sm_in || (k2 && k2_frames(k2_shut) < 40.0f); } /* the game's own PAUSE, also while it goes */
static bool sm_up(void) { return kh1_sm_on || sm_in || kh1_sm_black || sm_dark || (k2 && k2_frames(k2_shut) < 40.0f); }
static void sm_draw(void) {
    const float m[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    int i;
    sm_in += kh1_sm_on ? 4 : -4;
    if (sm_in < 0) sm_in = 0; else if (sm_in > 16) sm_in = 16;
    if (k2 && kh1_sm_black) sm_dark = k2_frames(k2_shut) >= K2_CUT && !sm_up_was ? 16 : 0; /* (KH2 cuts to black) */
    else sm_dark += kh1_sm_black ? 3 : -2;
    if (sm_dark < 0) sm_dark = 0; else if (sm_dark > 16) sm_dark = 16;
    if (k2 && (const u8 *)k2 != kh1_k2) { /* (given back, or read anew: pad.c) */
        if (kh1_sm_on && kh1_k2) k2 = (const K2File *)(const void *)kh1_k2;
        else if (kh1_sm_on) { linearFree(sm_t.data); sm_t.data = NULL; k2 = NULL; }
    }
    if (kh1_sm_on && !sm_up_was) k2_open = kh1_sm_tick;
    if (!kh1_sm_on && sm_up_was) k2_shut = svcGetSystemTick();
    sm_up_was = kh1_sm_on;
    if (kh1_sm_on && !sm_t.data && kh1_k2) { /* KH2's own */
        void *p;
        while (!(p = linearAlloc(128 * 128 * 4))) if (!evict(false)) break;
        if (p) {
            k2 = (const K2File *)(const void *)kh1_k2;
            memset(&sm_t, 0, sizeof sm_t);
            memcpy(p, kh1_k2 + k2->at[5], 128 * 128 * 4);
            GSPGPU_FlushDataCache(p, 128 * 128 * 4);
            sm_t.data = p; sm_t.fmt = GPU_RGBA8; sm_t.size = 128 * 128 * 4; sm_t.width = 128; sm_t.height = 128; sm_t.param = GPU_TEXTURE_MODE(GPU_TEX_2D);
            C3D_TexSetFilter(&sm_t, GPU_LINEAR, GPU_LINEAR);
            C3D_TexSetWrap(&sm_t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        }
    }
    if (kh1_sm_on && !sm_t.data) {
        void *p;
        while (!(p = linearAlloc(256 * 128 * 4))) if (!evict(false)) break;
        if (p) {
            memset(&sm_t, 0, sizeof sm_t);
            kh1_title_unpack(sm_pic, p, 256 * 128 * 4);
            GSPGPU_FlushDataCache(p, 256 * 128 * 4);
            sm_t.data = p; sm_t.fmt = GPU_RGBA8; sm_t.size = 256 * 128 * 4; sm_t.width = 256; sm_t.height = 128; sm_t.param = GPU_TEXTURE_MODE(GPU_TEX_2D);
            C3D_TexSetFilter(&sm_t, GPU_NEAREST, GPU_NEAREST);
            C3D_TexSetWrap(&sm_t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        } else printf("kh1-n3ds: the scene's pause: no memory for its picture\n");
        sm_hand = (float)kh1_sm_at;
        sm_n = 0;
    }
    C3D_FVUnifSet(GPU_VERTEX_SHADER, VSH_FVEC_uvm, 1, 1, 0, 0);
    matrix(0, m);
    if (sm_dark) sm_quad(0, 0, 400, 240, 0, 0, false, sm_c(sm_dark, 0));
    if (k2) {
        const u32 veil = (u32)(K2_DARK * 255.0f) << 24;
        if (!kh1_sm_on) { sm_in = 0; if (k2_frames(k2_shut) < K2_OFF) sm_quad(0, 0, 400, 240, 0, 0, false, veil); }
        else if (sm_in = 16, k2_frames(k2_open) >= K2_VEIL) { sm_quad(0, 0, 400, 240, 0, 0, false, veil); k2_draw(); }
    } else {
    if (sm_in) sm_quad(0, 0, 400, 240, 0, 0, false, sm_c(sm_in / 2, 0));
    if (sm_in && sm_t.data) {
        const float bob = (float)(sm_n++ % 24 < 12 ? sm_n % 12 : 12 - sm_n % 12) / 6.0f; /* (the hand's small beat to the right and back) */
        sm_quad(100, 79, 200, 26, 0, 0, true, sm_c(sm_in, 255));
        for (i = 0; i < 2; i++) {
            const float y = 112.0f + 19.0f * (float)i;
            sm_quad(100, y, 200, 18, 0, kh1_sm_at == i ? 48 : 28, true, sm_c(sm_in, 255));
            sm_quad(150, y + 1, 100, 16, i ? 100 : 0, 70, true, sm_c(sm_in, i && !kh1_sm_can ? 90 : 255));
        }
        sm_hand += ((float)kh1_sm_at - sm_hand) * 0.6f;
        sm_quad((float)(int)(117.5f + bob), (float)(int)(111.5f + 19.0f * sm_hand), 28, 18, 204, 0, true, sm_c(sm_in, 255));
    }
    }
    if (sm_in) sm_idle = 0;
    else if (sm_t.data && ++sm_idle > 8) { linearFree(sm_t.data); sm_t.data = NULL; k2 = NULL; sm_idle = 0; } /* (no picture still on its way has it) */
}
