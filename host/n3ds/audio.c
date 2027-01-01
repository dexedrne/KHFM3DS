/* The game's sound on the 3DS: the disc's own driver and the SPU2 (host/port/snd.c, spu2.c) on a thread that keeps the output's ring a
 * little ahead of what is heard.  Two outputs: the DSP, when the console's own firmware for it has been dumped to the card
 * (/3ds/dspfirm.cdc, Rosalina's menu or DSP1 make it), else CSND, the older sound hardware, which needs nothing. */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "n3ds.h"

#define RATE 48000
#define TICK 200                 /* snd.c's step: 240 a second */
#define FRAMES 8192u             /* the ring, 171 ms */
#define LEAD 3200u               /* mixed ahead: 67 ms */
#define GRAIN 600u               /* the DSP's buffers: 12.5 ms, */
#define WAVES 6u                 /* and how many it holds: 75 ms */

extern void (*kh1_snd_started)(void);
extern u32 (*kh1_snd_clock_us)(void);
void kh1_snd_set_lock(void (*l)(void), void (*u)(void));
void kh1_snd_threads_begin(void);
int kh1_snd_tick_step(void), kh1_snd_mix_step(s16 *out), kh1_spu2_voices_on(void);

static LightLock lock;
static s16 *left, *right, *both; /* CSND: a ring a side; the DSP: one of pairs */
static bool dsp;
static volatile bool runs;
static u32 made;                 /* frames mixed since the start */
static u64 t0;
static int ch[2];
static FILE *rec;
unsigned kh1_n3ds_snd_us[2], kh1_n3ds_snd_late, kh1_n3ds_snd_ticks; /* the driver, the mix; times the ring ran dry */
static u32 us(void) { return (u32)(svcGetSystemTick() * 62575 >> 24); }

static void *volatile keeper;    /* the thread that holds the driver's lock (its own storage's address) */
static void take(void) { LightLock_Lock(&lock); keeper = getThreadLocalStorage(); }
static void give_back(void) { keeper = NULL; LightLock_Unlock(&lock); }

/* ---- CSND: two channels round their rings for ever.  Its timer and the system tick come from one clock (a quarter of it), so what has
 * been heard is known from the time alone ---- */
#define TIMER 1396u /* 67,027,964 / 48,000: 48,014 a second */
static u32 csnd_heard(void) { return (u32)((svcGetSystemTick() - t0) / (4 * TIMER)); }
static void csnd_play(void) {
    memset(left, 0, FRAMES * 2); memset(right, 0, FRAMES * 2);
    GSPGPU_FlushDataCache(left, FRAMES * 2); GSPGPU_FlushDataCache(right, FRAMES * 2);
    csndPlaySound(ch[0], SOUND_FORMAT_16BIT | SOUND_REPEAT | SOUND_LINEAR_INTERP, RATE, 1.0f, -1.0f, left, left, FRAMES * 2);
    csndPlaySound(ch[1], SOUND_FORMAT_16BIT | SOUND_REPEAT | SOUND_LINEAR_INTERP, RATE, 1.0f, 1.0f, right, right, FRAMES * 2);
    t0 = svcGetSystemTick();
}
static bool csnd_start(void) {
    int i, n = 0;
    if (R_FAILED(csndInit())) return false;
    for (i = 0; i < 32 && n < 2; i++) if (csndChannels >> i & 1) ch[n++] = i;
    if (n < 2) return false;
    left = linearAlloc(FRAMES * 2); right = linearAlloc(FRAMES * 2);
    if (!left || !right) return false;
    csnd_play();
    return true;
}
/* The hardware goes round its rings whatever the app does: suspended (HOME, the lid), it would repeat the last sixth of a second for as
 * long as that lasts.  Off then, and from silence when the app is back */
static volatile bool away, back;
static aptHookCookie cookie;
static void apt_event(APT_HookType what, void *p) {
    (void)p;
    if (!runs || dsp) return; /* (ndsp has its own) */
    if (what == APTHOOK_ONSUSPEND || what == APTHOOK_ONSLEEP || what == APTHOOK_ONEXIT) {
        away = true;
        CSND_SetPlayState(ch[0], 0); CSND_SetPlayState(ch[1], 0);
        csndExecCmds(true);
    } else if (what == APTHOOK_ONRESTORE || what == APTHOOK_ONWAKEUP) { back = true; away = false; }
}

/* ---- the DSP: its buffers in turn ---- */
static ndspWaveBuf wave[WAVES];
static u32 queued;
static bool dsp_start(void) {
    float mix[12] = { 1.0f, 1.0f };
    if (R_FAILED(ndspInit())) return false;
    both = linearAlloc(GRAIN * WAVES * 4);
    if (!both) return false;
    memset(both, 0, GRAIN * WAVES * 4);
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspSetClippingMode(NDSP_CLIP_NORMAL); /* (the library starts it with the "soft" one, which bends all that is loud; the mix is held to 16 bits already, as the PS2's.  Seen in KH2FM-new3ds) */
    ndspChnReset(0);
    ndspChnSetInterp(0, NDSP_INTERP_POLYPHASE);
    ndspChnSetRate(0, RATE);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetMix(0, mix);
    return true;
}

/* a sound of the port's own over all that plays (a scene's pause: pad.c), 48,000 a second, one side; it stays in memory until the next is begun */
static const s16 *volatile sfx_from;
static volatile u32 sfx_left;
void kh1_n3ds_sfx(const s16 *p, u32 n) { sfx_left = 0; __dmb(); sfx_from = p; __dmb(); sfx_left = n; }
static void sfx_mix(s16 *out, unsigned n) {
    u32 i, k = sfx_left;
    const s16 *p = sfx_from;
    if (!k || !p) return;
    if (k > n) k = n;
    for (i = 0; i < k * 2; i++) { const s32 v = out[i] + p[i >> 1]; out[i] = (s16)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
    sfx_from = p + k;
    sfx_left -= k;
}
/* one step of the driver and its 200 frames */
static bool step(s16 *out) {
    u32 a = us(), b, c;
    kh1_snd_tick_step();
    b = us();
    if (!kh1_snd_mix_step(out)) return false;
    c = us();
    kh1_n3ds_snd_us[0] += b - a;
    kh1_n3ds_snd_us[1] += c - b;
    kh1_n3ds_snd_ticks++;
    kh1_n3ds_movie_mix(out, TICK);
    sfx_mix(out, TICK);
    if (rec) fwrite(out, 4, TICK, rec);
    return true;
}

/* Who mixes: the system allows an app one thread on core 1, and that is the drawing one (draw.c), so the sound has no core to itself:
 * on core 2, beside the graphics side, it took a fifth of the busiest core.  Instead every thread that has nothing to do carries out a
 * step (kh1_n3ds_idle: the game waiting for the graphics side or for the vblank, the graphics side out of packets, the drawing thread out
 * of orders or waiting for the chip), and the sound's own thread only when what is mixed ahead runs low.  One at a time, by a lock */
static LightLock mixing;
static u32 part;                 /* frames already in the DSP's next buffer */
unsigned kh1_n3ds_snd_by[4];     /* steps by core, the sound's own thread's last */

/* one step into the output, if it has room (the lock held) */
static bool one(void) {
    static s16 buf[TICK * 2];
    u32 i;
    if (dsp) {
        u32 q = queued % WAVES;
        ndspWaveBuf *w = &wave[q];
        s16 *at = both + (q * GRAIN + part) * 2;
        if (!part) {
            if (w->status != NDSP_WBUF_DONE && w->status != NDSP_WBUF_FREE) return false;
            if (queued > WAVES && wave[(queued - 1) % WAVES].status == NDSP_WBUF_DONE) kh1_n3ds_snd_late++;
        }
        if (!step(at)) memset(at, 0, TICK * 4);
        if ((part += TICK) < GRAIN) return true;
        part = 0;
        memset(w, 0, sizeof *w);
        w->data_vaddr = both + q * GRAIN * 2;
        w->nsamples = GRAIN;
        DSP_FlushDataCache(w->data_vaddr, GRAIN * 4);
        ndspChnWaveBufAdd(0, w);
        queued++;
    } else {
        u32 heard, at;
        if (away) return false;
        if (back) { back = false; csnd_play(); made = LEAD / 2; }
        heard = csnd_heard();
        if ((s32)(made - heard) >= (s32)LEAD) return false;
        if ((s32)(made - heard) < 64) { kh1_n3ds_snd_late++; made = heard + LEAD / 2; } /* too late: a gap, not old sound */
        if (!step(buf)) memset(buf, 0, sizeof buf);
        for (i = 0; i < TICK; i++) {
            at = (made + i) & (FRAMES - 1);
            left[at] = buf[i * 2]; right[at] = buf[i * 2 + 1];
        }
        at = made & (FRAMES - 1);
        if (at + TICK <= FRAMES) { GSPGPU_FlushDataCache(left + at, TICK * 2); GSPGPU_FlushDataCache(right + at, TICK * 2); }
        else { GSPGPU_FlushDataCache(left, FRAMES * 2); GSPGPU_FlushDataCache(right, FRAMES * 2); }
        made += TICK;
    }
    return true;
}

unsigned kh1_n3ds_snd_ahead(void) {
    u32 i, n = part;
    if (!dsp) return made - csnd_heard();
    for (i = 0; i < WAVES; i++) {
        if (wave[i].status == NDSP_WBUF_QUEUED) n += GRAIN;
        else if (wave[i].status == NDSP_WBUF_PLAYING) { u32 at = ndspChnGetSamplePos(0); n += at < GRAIN ? GRAIN - at : 0; }
    }
    return n;
}

/* less than half of what is mixed ahead is left */
static bool low(void) {
    if (!dsp) return !away && (back || (s32)(made - csnd_heard()) < (s32)LEAD / 2);
    u32 i, n = 0;
    for (i = 0; i < WAVES; i++) n += wave[i].status == NDSP_WBUF_QUEUED || wave[i].status == NDSP_WBUF_PLAYING;
    return n <= WAVES / 2;
}

/* a thread with nothing to do: true when it did a step of the sound (about a millisecond), so it looks at its own work again */
int kh1_n3ds_idle(int core) {
    bool did;
    if (core) kh1_n3ds_ends(); /* (threads.c) */
    if (core == 2 && keeper != getThreadLocalStorage()) kh1_n3ds_where_me(1); /* (the graphics side's thread: the first to idle there) */
    if (!runs || keeper == getThreadLocalStorage() || LightLock_TryLock(&mixing)) return 0;
    did = one();
    LightLock_Unlock(&mixing);
    if (did) kh1_n3ds_snd_by[core]++;
    return did;
}

static void thread(void *p) {
    (void)p;
    while (!kh1_n3ds_closing) {
        bool did = false;
        if (low()) {
            LightLock_Lock(&mixing);
            did = one();
            LightLock_Unlock(&mixing);
        }
        if (did) kh1_n3ds_snd_by[3]++;
        else svcSleepThread(4000000);
    }
}

/* the driver is loaded (host/null/plat_null.c): the output and its thread */
static void started(void) {
    s32 prio = 0x30;
    int core;
    Thread t;
    const char *e = getenv("KH1_N3DS_SNDREC"), *o = getenv("KH1_N3DS_SNDOUT");
    if (e) rec = fopen(e, "wb");
    dsp = !(o && !strcmp(o, "csnd")) && dsp_start();
    if (!dsp && !csnd_start()) { printf("kh1-n3ds: sound: no output\n"); return; }
    kh1_snd_threads_begin();
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    e = getenv("KH1_N3DS_SNDCORE");
    core = e ? atoi(e) : 2;
    LightLock_Init(&mixing);
    if (!dsp) made = csnd_heard() + LEAD / 2;
    t = kh1_n3ds_thread(thread, NULL, 32 * 1024, prio - 2, core);
    if (!t) t = kh1_n3ds_thread(thread, NULL, 32 * 1024, prio - 2, core = -2);
    runs = t != NULL;
    aptHook(&cookie, apt_event, NULL);
    printf("kh1-n3ds: sound: %s, on core %d: %s\n", dsp ? "the DSP" : "CSND", core, runs ? "runs" : "REFUSED");
}

/* KH1_HOST_SNDPROF=1: the mix by pass (spu2.c), ms of a second of sound */
extern int kh1_spu2_prof;
extern u64 (*kh1_spu2_clock_ns)(void);
extern u64 kh1_spu2_prof_ns[7];
static u64 ns(void) { return svcGetSystemTick() * 1000 / 268; }
void kh1_n3ds_audio_prof(unsigned ticks) {
    static const char *const name[7] = { "noise", "envelopes", "waves", "decoding", "sums", "reverb", "master" };
    int i;
    if (!kh1_spu2_prof || !ticks) return;
    printf("kh1-n3ds: sound, ms a second:");
    for (i = 0; i < 7; i++) { printf(" %s %.1f", name[i], (double)kh1_spu2_prof_ns[i] / 1e6 * 240 / ticks); kh1_spu2_prof_ns[i] = 0; }
    printf("\n");
}
void kh1_n3ds_audio_init(void) {
    LightLock_Init(&lock);
    kh1_snd_set_lock(take, give_back);
    kh1_snd_clock_us = us;
    kh1_spu2_clock_ns = ns;
    kh1_snd_started = started;
}
void kh1_n3ds_audio_stop(void) {
    if (!runs) return;
    runs = false;
    LightLock_Lock(&mixing); /* the step being mixed ends; no other begins (never given back) */
    if (dsp) ndspExit();
    else { CSND_SetPlayState(ch[0], 0); CSND_SetPlayState(ch[1], 0); csndExecCmds(true); csndExit(); }
}
