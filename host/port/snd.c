/* The game's sound server (RPC 17) on the port (docs/sound-spec.md "The IOP on the port"): the
 * user's own IOP sound driver, LIBSSL.IRX from the disc image's root, run by host/port/iop.c over
 * host/port/spu2.c.  src/sound/snd_rpc.c stays as it is: platform/iop.h's PlatSifCallRpc hands its
 * calls here (host/null/plat_null.c) when the driver is loaded, and the null server
 * (host/null/sound.c) answers them otherwise (no disc image, or the sound off).
 *
 * Two ways to run it:
 *   - with threads (the Vita, host/vita/audio.c): a tick thread runs the driver's 240 Hz ticks
 *     (kh1_snd_tick_step) a few ticks ahead of a mixer thread (kh1_snd_mix_step), which applies
 *     each tick's SPU2 writes and mixes its 200 samples (spu2.c's deferred mode); the game thread's
 *     queue sends (RPC 30, every frame) are copied into a FIFO and run by the tick thread before its
 *     next tick, so the game does not wait for the driver; the other calls (the game reads their
 *     answer) drain the FIFO and run at once.  One lock (kh1_snd_set_lock) keeps the game thread
 *     and the tick thread out of each other.
 *   - without one (the host runner): every call runs at once and kh1_snd_frame (kh1_host_vblank)
 *     runs four ticks a frame, mixing into an optional WAV file (KH1_HOST_SND=wav:FILE).
 *
 * Not part of the PS2 build. */
#include "common.h"
#include "iop.h"

int printf(const char *, ...);
int snprintf(char *, unsigned int, const char *, ...);
void *memcpy(void *, const void *, unsigned int);
char *getenv(const char *);
int strncmp(const char *, const char *, unsigned int);
int kh1_cd_image_is_open(void);
int kh1_cd_image_search(const char *name, u32 *lsn, u32 *size);
int kh1_cd_image_read(u32 lsn, u32 n, void *buf);
void kh1_spu2_reset(void);
void kh1_spu2_mix(s16 *out, int frames);
int kh1_spu2_find_presets(const u8 *irx, u32 size);

#define SND_SID 17
#define SND_TICK_SAMPLES 200 /* 48000 / 240 */
#define SND_FIFO 16 /* about five frames of sends queue while the Vita's mixer is ahead */
#define SND_MSG 0x2000

static int snd_on;
static int snd_threaded;
static void (*snd_lock_fn)(void);
static void (*snd_unlock_fn)(void);

/* the queued RPC 30 sends (threaded mode) */
static u8 fifo_buf[SND_FIFO][SND_MSG];
static int fifo_size[SND_FIFO];
static u32 fifo_num[SND_FIFO];
static volatile int fifo_head, fifo_tail;

u32 kh1_snd_ticks, kh1_snd_rpcs, kh1_snd_fifo_full;
unsigned long kh1_host_frame(void);

static void lock(void) { if (snd_lock_fn) snd_lock_fn(); }
static void unlock(void) { if (snd_unlock_fn) snd_unlock_fn(); }

void kh1_snd_set_lock(void (*l)(void), void (*u)(void)) {
    snd_lock_fn = l;
    snd_unlock_fn = u;
}

int kh1_snd_active(void) { return snd_on; }

/* #514 (docs/sound-boot-hang.md): the status block's transfer count (+0x1F00, D_0063F540) with the driver on a thread
 * of its own.  The boot (src/sound/sndctl.c func_0011cd20) queues the sound bank's two transfers, adding one each to the
 * count, sends the queue and then loops while the count is ZERO, a vblank a turn: the PS2's transfers take their
 * time, so its count is seen up.  Here they are done in the tick that takes them: when the tick thread ran the queue before the
 * game thread's first look, the driver's 0 was already there and nothing would ever raise it again (a black screen,
 * 1 of 134 console runs).  So a sent transfer stays in the count until the game has been through a vblank after the
 * send: its first look comes before that vblank.  kh1_snd_count_hold=0: the driver's writes as they come */
#define SND_COUNT 0x1F00
int kh1_snd_count_hold = 1;
u32 kh1_snd_count_held; /* the driver's zeros held back so far */
unsigned long kh1_host_frame(void);
extern void (*kh1_iop_sif_put)(u8 *dst, const u8 *from, u32 size); /* iop.c: the driver's writes to the EE */
static volatile s32 *count_ee;   /* the EE's word */
static int count_unseen;         /* a queue with transfers was sent and no vblank has passed on the game thread */
static unsigned long count_frame; /* the frame of that send */
static s32 count_owed;           /* what the held-back zero still has to take off the word */

/* the driver's write to the EE (iop.c sceSifSetDma), under the lock */
static void sif_put(u8 *dst, const u8 *from, u32 size) {
    u8 *w = (u8 *)count_ee;
    if (w && dst <= w && w + 4 <= dst + size) {
        u32 at = (u32)(w - dst);
        s32 v;
        memcpy(&v, from + at, 4);
        if (count_unseen && v <= 0) {
            memcpy(dst, from, at);
            memcpy(w + 4, from + at + 4, size - at - 4);
            count_owed = *count_ee;
            kh1_snd_count_held++;
            return;
        }
        count_owed = 0;
    }
    memcpy(dst, from, size);
}

/* a queue the game thread sends, under the lock: its transfers (commands 3, 4, 0xB and 0x28) */
static void count_sent(const s32 *q, int ssize) {
    int i, n = 0;
    for (i = 0; i < ssize / 32 && q[i * 8] != -1; i++) {
        s32 c = q[i * 8];
        if (c == 3 || c == 4 || c == 0xB || c == 0x28) n++;
    }
    if (!n || !count_ee || !kh1_snd_count_hold) return;
    count_unseen = 1;
    count_frame = kh1_host_frame();
    if (*count_ee <= 0) *count_ee = n; /* the driver wrote its own count over the EE's additions before the send */
}

/* the tick thread, under the lock, the queue drained: the held-back zero once the game has been through a vblank.
 * Taken off rather than written: the game may have added its next transfers since */
static void count_release(void) {
    if (!count_unseen || kh1_host_frame() == count_frame) return;
    count_unseen = 0;
    if (count_owed) __sync_fetch_and_sub(count_ee, count_owed);
    count_owed = 0;
}

/* the driver from the disc: 0 when it is running */
int kh1_snd_start(void) {
    static u8 irx[0x20000];
    u32 lsn, size;
    if (snd_on) return 0;
    if (!kh1_cd_image_is_open() || !kh1_cd_image_search("\\LIBSSL.IRX;1", &lsn, &size)) {
        printf("kh1-snd: no LIBSSL.IRX on the disc image: no sound\n");
        return -1;
    }
    if (size > sizeof irx || !kh1_cd_image_read(lsn, (size + 2047) / 2048, irx)) {
        printf("kh1-snd: LIBSSL.IRX (%u bytes) could not be read\n", size);
        return -1;
    }
    kh1_spu2_reset();
    {
        /* libsd's reverb presets, from the disc's own LIBSD.IRX (spu2.c) */
        static u8 sd[0x10000];
        u32 sl, ss;
        if (kh1_cd_image_search("\\LIBSD.IRX;1", &sl, &ss) && ss <= sizeof sd &&
            kh1_cd_image_read(sl, (ss + 2047) / 2048, sd) && kh1_spu2_find_presets(sd, ss) == 0)
            printf("kh1-snd: reverb presets from LIBSD.IRX\n");
        else
            printf("kh1-snd: no reverb presets (LIBSD.IRX): reverb off\n");
    }
    if (kh1_iop_load(irx, size) != 0) {
        printf("kh1-snd: the sound driver did not start: no sound\n");
        return -1;
    }
    printf("kh1-snd: sound driver LIBSSL.IRX (%u bytes) running, tick %u Hz\n", size, kh1_iop_timer_hz());
    snd_on = 1;
    return 0;
}

static void run_rpc(u32 num, const void *send, int ssize, void *recv, int rsize) {
    kh1_snd_rpcs++;
    kh1_iop_rpc(SND_SID, num, send, ssize, recv, rsize);
}

static void drain(void) {
    while (fifo_tail != fifo_head) {
        int t = fifo_tail;
        run_rpc(fifo_num[t], fifo_buf[t], fifo_size[t], 0, 0);
        fifo_tail = (t + 1) % SND_FIFO;
    }
}

/* The driver's two music slots (LIBSSL.IRX: 180 bytes each at 0xE0350: the state at +0, 0 not playing; the bar, the beat and its fraction at +0x18,
 * +0x19, +0x1A; paused (2) at +8; bit 7 of +0x46 "the other one begins at my next even bar", set by RPC 0x2F; the bars that makes even at +0x47).
 * RPC 0x30 answers a slot's state: event/sound.c func_001e8b50 waits for it (script library 505) */
#ifndef KH1_IOP_BASE
#define KH1_IOP_BASE 0x00040000 /* where iop.c loads the driver */
#endif
#define SND_MUSIC 0xE0350u
static const u8 *music_slot(int i) { return kh1_iop_ram + KH1_IOP_BASE + SND_MUSIC + 180u * (u32)i; }
int kh1_snd_music_state(int i) { return snd_on ? (s8)music_slot(i & 1)[0] : -1; }
void kh1_snd_music_print(const char *what) {
    int i;
    if (!snd_on) return;
    printf("kh1-music: frame %lu, tick %u: %s", kh1_host_frame(), kh1_snd_ticks, what);
    for (i = 0; i < 2; i++) {
        const u8 *p = music_slot(i);
        printf("; slot %d: state %d, bar %d beat %d+%d of %d, next %d, held %d, volume %d", i, (s8)p[0], (s8)p[0x18], (s8)p[0x19], *(const s16 *)(p + 0x1A), p[0x47],
               p[0x46] >> 7, (s8)p[8], *(const s16 *)(p + 0x24));
    }
    printf("\n");
}

/* RPC 0x2F (script library 504): the track of a slot follows the other slot's at that one's next even bar; at once when nothing plays there.  A track
 * being faded out ends with its fade, whatever was to follow it: the driver forgets that, and a scene that waits for the new track (library 505) waits
 * for ever.  So it was on a console after the Dive's last fight (2026-12-29, two of two): the boss's death fades his music out over some seconds, and the
 * new track, off the disc a good while after that on a PS2, is off a memory card within a tenth of a second.  Where the even bar came just before
 * the fade's end the new track began at the fade's last volume, all but silent.  So a request that comes in such a fade is kept until the old
 * track is over, then handed on: what the driver sees when the disc is slow.  A new volume for the old track, or anything ordered for the new one's
 * slot, ends the keeping (handed on, or dropped) */
int kh1_snd_follow_hold = 1;   /* 0: as the driver has it */
u32 kh1_snd_follow_held;       /* requests kept so far */
static int follow = -1;        /* the slot whose track waits, -1 none */
static int fading_out(int i) { /* +0x24 the volume, +0x26 the one it goes to, +0x28 the steps left */
    const u8 *p = music_slot(i);
    return (s8)p[0] != 0 && *(const s16 *)(p + 0x28) > 0 && *(const s16 *)(p + 0x26) == 0;
}
static void follow_on(void) { /* the tick thread, under the lock, after each tick */
    s32 slot = follow;
    if (slot < 0 || fading_out(slot ^ 1)) return;
    follow = -1;
    run_rpc(0x2F, &slot, 4, 0, 0);
}
static void follow_orders(const s32 *q, int ssize) { /* a queue the game sends: a slot emptied, started or stopped by name no longer waits */
    int i;
    for (i = 0; i < ssize / 32 && q[i * 8] != -1; i++)
        if (((q[i * 8] == 0xC || q[i * 8] == 0xD) && q[i * 8 + 1] == follow) || (q[i * 8] == 0x26 && (u32)q[i * 8 + 1] < 2 && q[i * 8 + 2] == follow)) follow = -1;
}

/* PlatSifCallRpc for server 17 (from the game thread) */
void kh1_snd_rpc(unsigned num, void *send, int ssize, void *recv, int rsize) {
    if (ssize > SND_MSG) ssize = SND_MSG;
    if (num == 0x2F && send && ssize >= 4) { char w[40]; snprintf(w, sizeof w, "slot %d is to follow", (int)*(const s32 *)send); kh1_snd_music_print(w); }
    if (num == 30 && send) { /* the queue's music orders, for the log: a track sent, started, stopped, its volume, a slot emptied */
        const s32 *q = send;
        int i;
        for (i = 0; i < ssize / 32 && q[i * 8] != -1; i++) {
            const s32 *c = q + i * 8;
            char w[80];
            if (c[0] < 0xB || (c[0] > 0xE && c[0] != 0x26) || (c[0] == 0x26 && ((u32)c[1] > 1 || (u32)c[2] > 1))) continue;
            snprintf(w, sizeof w, "%s %d %d %d", c[0] == 0xB ? "sent" : c[0] == 0xC ? "start" : c[0] == 0xD ? "stop" : c[0] == 0xE ? "volume" : "emptied",
                     (int)c[1], (int)c[2], (int)c[3]);
            kh1_snd_music_print(w);
        }
    }
    if (num == 0 && send && ssize >= 4) { /* the bind: the status block's address */
        lock();
        count_ee = (volatile s32 *)(unsigned long)(((const u32 *)send)[0] + SND_COUNT);
        count_unseen = 0;
        count_owed = 0;
        unlock();
    }
    if (snd_threaded && num == 30 && send && ssize > 0) {
        /* the queue: the answer is never read (sound-spec 1), the audio thread runs it */
        int h;
        lock();
        h = fifo_head;
        if ((h + 1) % SND_FIFO == fifo_tail) {
            kh1_snd_fifo_full++;
            drain();
        }
        memcpy(fifo_buf[h], send, (unsigned)ssize);
        fifo_size[h] = ssize;
        fifo_num[h] = num;
        fifo_head = (h + 1) % SND_FIFO;
        count_sent(send, ssize);
        if (follow >= 0) follow_orders(send, ssize);
        unlock();
        return;
    }
    lock();
    drain();
    if (num == 0x2F && snd_threaded && kh1_snd_follow_hold && send && ssize >= 4 && (u32)*(const s32 *)send < 2 && fading_out(*(const s32 *)send ^ 1)) {
        follow = *(const s32 *)send; /* (its answer is the slot, as asked: the buffer is the same) */
        kh1_snd_follow_held++;
        unlock();
        return;
    }
    run_rpc(num, send, ssize, recv, rsize);
    unlock();
}

/* ---- the Vita's two threads (host/vita/audio.c) ----
 * The tick thread runs the driver's ticks (and the queued sends before each) up to SND_AHEAD ticks
 * ahead of the mixer; spu2.c's deferred mode logs each tick's writes to the SPU2, and the mixer
 * applies one tick's writes and mixes its 200 samples. */
#define SND_AHEAD 8 /* ticks: 33 ms */
static volatile u32 ticks_run, ticks_mixed;
void kh1_spu2_set_deferred(int on);
u32 kh1_spu2_log_room(void);
void kh1_spu2_tick_mark(void);
int kh1_spu2_apply_tick(void);

void kh1_snd_threads_begin(void) {
    lock();
    snd_threaded = 1;
    kh1_iop_sif_put = sif_put;
    kh1_spu2_set_deferred(1);
    unlock();
}

/* the tick thread: 1 when it ran a tick, 0 when it is far enough ahead (or the log is full) */
/* 2026-11-09: where the tick thread's time goes (the Vita's sound line): waiting for the lock (the game thread holds
 * it while it runs an RPC whose answer it reads), running the queued sends, and the ticks; the clock is audio.c's */
u32 (*kh1_snd_clock_us)(void);
u32 kh1_snd_lock_us, kh1_snd_drain_us, kh1_snd_drain_insns;

/* the Vita's watchdog: hold the driver still (iopcbab=1 switches its callbacks between two calls) */
void kh1_snd_lock_driver(int on) {
    if (on) lock();
    else unlock();
}

int kh1_snd_tick_step(void) {
    u32 t0 = 0, t1, t2, i0;
    if (ticks_run - ticks_mixed >= SND_AHEAD || kh1_spu2_log_room() < 4096) return 0;
    if (kh1_snd_clock_us) t0 = kh1_snd_clock_us();
    lock();
    i0 = kh1_iop_insns;
    if (kh1_snd_clock_us) {
        t1 = kh1_snd_clock_us();
        drain();
        t2 = kh1_snd_clock_us();
        kh1_snd_lock_us += t1 - t0;
        kh1_snd_drain_us += t2 - t1;
    } else
        drain();
    kh1_snd_drain_insns += kh1_iop_insns - i0;
    count_release();
    kh1_iop_tick();
    if (follow >= 0) follow_on();
    kh1_snd_ticks++;
    kh1_spu2_tick_mark();
    unlock();
    ticks_run++;
    return 1;
}

/* the mixer: the next tick's SND_TICK_SAMPLES 48 kHz stereo samples; 0 when no tick is ready */
int kh1_snd_mix_step(s16 *out) {
    if (!kh1_spu2_apply_tick()) return 0;
    kh1_spu2_mix(out, SND_TICK_SAMPLES);
    __sync_synchronize();
    ticks_mixed++;
    return SND_TICK_SAMPLES;
}

/* ---- the host runner: four ticks a frame, an optional WAV file ---- */

typedef struct _FILE FILE;
FILE *fopen(const char *, const char *);
unsigned int fwrite(const void *, unsigned int, unsigned int, FILE *);
int fseek(FILE *, long, int);
int fflush(FILE *);
static FILE *wav;
static u32 wav_bytes;

static void wav_header(void) {
    u8 h[44];
    static const u8 fmt[16] = { 16, 0, 0, 0, 1, 0, 2, 0, 0x80, 0xBB, 0, 0, 0, 0xEE, 2, 0 };
    u32 riff = 36 + wav_bytes;
    memcpy(h, "RIFF", 4);
    h[4] = (u8)riff; h[5] = (u8)(riff >> 8); h[6] = (u8)(riff >> 16); h[7] = (u8)(riff >> 24);
    memcpy(h + 8, "WAVEfmt ", 8);
    memcpy(h + 16, fmt, 16);
    h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4);
    h[40] = (u8)wav_bytes; h[41] = (u8)(wav_bytes >> 8); h[42] = (u8)(wav_bytes >> 16); h[43] = (u8)(wav_bytes >> 24);
    fseek(wav, 0, 0);
    fwrite(h, 1, 44, wav);
    fseek(wav, 0, 2);
}

/* KH1_HOST_SND=iop runs the driver; =wav:FILE also writes what it plays (from host/null/main.c) */
int kh1_snd_host_init(void) {
    const char *s = getenv("KH1_HOST_SND");
    if (!s || (strncmp(s, "iop", 3) != 0 && strncmp(s, "wav:", 4) != 0)) return 0;
    if (!strncmp(s, "wav:", 4)) {
        wav = fopen(s + 4, "wb");
        if (wav) wav_header();
        else printf("kh1-snd: %s: cannot write\n", s + 4);
    }
    return 1;
}

void kh1_snd_frame(void) {
    static s16 buf[SND_TICK_SAMPLES * 2];
    int i;
    if (!snd_on || snd_threaded) return;
    for (i = 0; i < 4; i++) {
        kh1_iop_tick();
        kh1_snd_ticks++;
        kh1_spu2_mix(buf, SND_TICK_SAMPLES);
        if (wav) {
            fwrite(buf, 4, SND_TICK_SAMPLES, wav);
            wav_bytes += SND_TICK_SAMPLES * 4;
        }
    }
    if (wav && (kh1_snd_ticks & 255) == 0) {
        wav_header();
        fflush(wav);
    }
}

void kh1_snd_host_end(void) {
    if (wav) {
        wav_header();
        fflush(wav);
    }
}
