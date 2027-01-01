/* The lower screen at the title: its emblem floating and glowing and its prompt fading.  The pictures (title_pics.h) are
 * drawn by tools/n3ds/title/title.swift and packed by pack.py there.
 * The title (dktitle.x func_00f228c8): its logo, state 26, takes any button, so a touch is START there and the prompt shows; its menu, 27, is
 * the buttons', so it does not. */
#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "n3ds.h"
#include "title_pics.h"

enum { W = 320, H = 240 };
extern unsigned char kh1_memmap[];
extern const char *PlatOvlCurrent(void);
extern unsigned char *D_002E26A0[];

static u16 *whole, *step;     /* the first step, all of it; of the one shown, what differs (0: nothing) */
static u8 *ask;               /* how much of each pixel is the prompt's, 0 .. 15 */
static int step_is = -1, ask_was = -1;
static volatile int touched;  /* vblanks of START left to give */

static bool dim;
static u16 lit(u16 v) { return dim ? (u16)(v >> 1 & 0x7BEF) : v; }
static void unpack(const u8 *p, u8 *o, size_t n) { /* pack.py lz */
    u8 *end = o + n;
    unsigned f = 0, k = 8, l;
    while (o < end) {
        if (k == 8) { f = *p++; k = 0; }
        if (f >> k++ & 1) {
            unsigned v = p[0] << 8 | p[1];
            const u8 *from = o - (v & 4095) - 1;
            p += 2;
            l = (v >> 12) + 3;
            if (l == 18) l += *p++;
            while (l-- && o < end) *o++ = *from++;
        } else *o++ = *p++;
    }
}

void kh1_title_unpack(const u8 *p, u8 *o, size_t n) { unpack(p, o, n); } /* (scenemenu.h) */
int kh1_title_state(void) { /* 0: not the title */
    const char *o = PlatOvlCurrent();
    return o && !strcmp(o, "dktitle.x") ? *(volatile s32 *)(kh1_memmap + 0xF2C708 - 0x6A0000) + 1 : 0;
}
/* the title, from the start of the game or the way back to it until there is a room */
bool kh1_title_now(void) {
    static bool title = true;
    static int rooms = -1; /* KH1_N3DS_ROOMS=1: a test that goes into a room straight from the title, whose program stays the current one */
    if (rooms < 0) rooms = getenv("KH1_N3DS_ROOMS") != NULL;
    if (kh1_title_state() && !(rooms && D_002E26A0[0])) title = true;
    else if (D_002E26A0[0]) title = false;
    return title;
}
/* the buttons the lower screen presses (pad.c): START for a moment after a touch of the logo */
bool kh1_title_start(void) {
    if (!touched) return false;
    touched--;
    return true;
}

/* the picture without its prompt, 320 x 240 in rows: the field map's where a room has no chart (fieldmap.c) */
void kh1_title_into(u16 *pixels) { unpack(title_whole, (u8 *)pixels, W * H * 2); }

void kh1_title_leave(void) {
    free(whole); free(step); free(ask);
    whole = step = NULL;
    ask = NULL;
    step_is = ask_was = -1;
}

/* 20 times a second, on the writer's thread (fieldmap.c); tap: a new touch.  false: no memory for it */
bool kh1_title_tick(bool tap) {
    const int at = kh1_title_state();
    const bool logo = at == 26 + 1;
    static int was;
    if (at != was && (at == 27 || at == 28 || was == 27)) { extern unsigned long kh1_host_frame(void); printf("kh1-n3ds: title: %s, vblank %lu\n", logo ? "the logo" : at == 28 ? "the menu" : "on its way", kh1_host_frame()); }
    was = at;
    const u32 ms = (u32)osGetTime();
    /* (ease-in-out, there and back: 3.8 s the emblem, 1.9 s the prompt) */
    const float a = 0.5f - 0.5f * cosf((float)(ms % 3800) / 3800.0f * 6.2831853f), b = 0.5f + 0.5f * cosf((float)(ms % 1900) / 1900.0f * 6.2831853f);
    const bool film = kh1_n3ds_movie_on(); /* at half its light, and still: the film has the time */
    const int s = film ? 0 : (int)(a * (TITLE_STEPS - 1) + 0.5f), q = logo && !film ? (int)((0.35f + 0.65f * b) * 32.0f + 0.5f) : 0;
    u16 *fb = (u16 *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    const bool first = !whole, all = first || film != dim;
    int x, y;
    if (tap && logo) { touched = 6; printf("kh1-n3ds: title: touched\n"); }
    if (!fb) return true;
    if (first) {
        whole = malloc(W * H * 2);
        step = malloc(LOGO_W * LOGO_H * 2);
        ask = malloc(ASK_W * ASK_H);
        if (!whole || !step || !ask) { kh1_title_leave(); return false; }
        unpack(title_whole, (u8 *)whole, W * H * 2);
        unpack(title_ask, ask, ASK_W * ASK_H);
    }
    if (s == step_is && q == ask_was && !all) return true;
    if (all) {
        dim = film;
        for (x = 0; x < W; x++) for (y = 0; y < H; y++) fb[x * H + H - 1 - y] = lit(whole[y * W + x]);
    }
    if (s != step_is || all) {
        if (s) unpack(title_step[s], (u8 *)step, LOGO_W * LOGO_H * 2);
        else memset(step, 0, LOGO_W * LOGO_H * 2);
        for (x = 0; x < LOGO_W; x++) for (y = 0; y < LOGO_H; y++) {
            const u16 v = step[y * LOGO_W + x];
            fb[(x + LOGO_X) * H + H - 1 - (y + LOGO_Y)] = lit(v ? v : whole[(y + LOGO_Y) * W + x + LOGO_X]);
        }
    }
    for (x = 0; x < ASK_W; x++) for (y = 0; y < ASK_H; y++) { /* the prompt over whatever of the glow is there */
        const int px = x + ASK_X, py = y + ASK_Y, m = ask[y * ASK_W + x] * q;
        const bool in = px >= LOGO_X && px < LOGO_X + LOGO_W && py >= LOGO_Y && py < LOGO_Y + LOGO_H;
        u16 v = in ? step[(py - LOGO_Y) * LOGO_W + px - LOGO_X] : 0;
        if (!v) v = whole[py * W + px];
        if (m) {
            int r = (v >> 11) * 255 / 31, g = (v >> 5 & 63) * 255 / 63, c = (v & 31) * 255 / 31;
            r += (ASK_R - r) * m / 480; g += (ASK_G - g) * m / 480; c += (ASK_B - c) * m / 480;
            v = (u16)((r >> 3) << 11 | (g >> 2) << 5 | c >> 3);
        }
        fb[px * H + H - 1 - py] = lit(v);
    }
    step_is = s;
    ask_was = q;
    GSPGPU_FlushDataCache(fb, W * H * 2);
    return true;
}
