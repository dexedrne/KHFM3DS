/* The films on the 3DS: host/port/movie.c's back end (platform/movieplay.h).  The PS2's own film files are read from the player's
 * disc image and decoded by host/port/moviedec.c, as host/vita/movie.c does; what is the 3DS's own here:
 *   - the console's colour converter (Y2R) turns a decoded picture into a texture's own layout, so the chip draws it at once;
 *   - the sound goes into the game's (audio.c adds it to each step, 48 kHz both), and what has been heard of it is the clock: a
 *     picture that is late is left out, never the sound;
 *   - a reader and two decoders, below the game's and the graphics side's threads on their cores, which rest while a film plays.
 * render.c asks for the picture that is due with each frame. */
#include <3ds.h>
#include <citro3d.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "n3ds.h"
#include "gpu.h"
#include "draw.h"
#include "../include/platform/movieplay.h"

/* platform/moviedec.h's, which takes the game's names for the types (libctru's differ) */
#define KH1_MVD_RATE 48000
#define KH1_MVD_FPS 30
#define KH1_MVD_SOUND_FRAMES 6400
#define KH1_MVD_MAX_SOUND 4
typedef struct { int width, height, pictures; u32 data; } KH1MvdHeader;
typedef struct { int nsound; const u8 *sound[KH1_MVD_MAX_SOUND]; int sound_len[KH1_MVD_MAX_SOUND], sound_mode[KH1_MVD_MAX_SOUND]; const u8 *picture; int picture_len; } KH1MvdChunk;
int kh1_mvd_header(const u8 *head, KH1MvdHeader *h);
int kh1_mvd_chunk(const u8 *d, int n, KH1MvdChunk *c);
int kh1_mvd_sound(const u8 *src, int n, int mode, s16 *out);
int kh1_mvd_picture(const u8 *pkt, int n, int w, int h, u8 *y, int ystride, u8 *cb, u8 *cr, int cstride);

void *func_00120190(s32 name); /* src/io/discfile.c: KINGDOM.IDX's entry for a name */
void *kh1_cd_image_reader_open(void);
int kh1_cd_image_reader_read(void *r, u32 lsn, u32 n, void *buf);
void kh1_cd_image_reader_close(void *r);
unsigned kh1_n3ds_us(void);

#define SLOTS 5
void kh1_n3ds_k2_room(bool keep); /* pad.c */
#define CHUNKS 14    /* of the disc read ahead, a picture each: 6 at least, the others while there is memory to spare */
#define WORKERS 2
#define RING 65536u /* stereo samples read ahead: 1.4 s */
#define PER_PIC (KH1_MVD_RATE / KH1_MVD_FPS)
enum { FREE, DECODING, READY, SHOWN, RETIRED };
enum { NONE, PENDING, TAKEN };

typedef struct { C3D_Tex t; int state, index; } Slot;
typedef struct { u8 *buf; int state, index, off, len; } Chunk;

static LightLock lock, y2r;
static Handle y2r_end;
static volatile bool is_open, playing, paused, quit, failed, read_all;
static void *file;
static KH1MvdHeader head;
static u32 lsn, size, *offs;
static Slot slot[SLOTS];
static int nslots, current;
static Chunk chunk[CHUNKS];
static int nchunks;
static s16 *ring;
static volatile u32 ring_w, ring_r, t_heard;
static volatile u32 fade_n, fade_t;
static u8 *planes[WORKERS];
static Thread th[1 + WORKERS];
static u32 n_dec, n_err, n_late, n_shown, us_dec, us_max, us_conv, us_read, t_begin;

static void lk(void) { LightLock_Lock(&lock); }
static void ulk(void) { LightLock_Unlock(&lock); }

/* the picture whose sound is being heard */
static int due(void) {
    u32 ahead = kh1_n3ds_snd_ahead(), c = ring_r;
    return c > ahead ? (int)((c - ahead) / PER_PIC) : 0;
}

/* audio.c, with each step: the film's sound on top of the game's */
void kh1_n3ds_movie_mix(s16 *out, unsigned n) {
    unsigned i, have;
    s32 gain = 32768;
    if (!playing || paused || !ring) return;
    have = ring_w - ring_r;
    if (have < n && !read_all) return; /* (not read yet: the clock waits) */
    if (fade_n) {
        u32 t = kh1_n3ds_us() - fade_t, len = fade_n * 33333u;
        gain = t >= len ? 0 : (s32)((u64)32768 * (len - t) / len);
    }
    for (i = 0; i < n && i < have; i++) {
        const s16 *s = ring + ((ring_r + i) & (RING - 1)) * 2;
        s32 a = out[i * 2] + (s[0] * gain >> 15), b = out[i * 2 + 1] + (s[1] * gain >> 15);
        out[i * 2] = (s16)(a > 32767 ? 32767 : a < -32768 ? -32768 : a);
        out[i * 2 + 1] = (s16)(b > 32767 ? 32767 : b < -32768 ? -32768 : b);
    }
    ring_r += n; /* (past the end: silence, the clock going on to the last picture) */
    if ((s32)(ring_w - ring_r) < 0) ring_w = ring_r;
    t_heard = kh1_n3ds_us();
}

static void reader(void *p) {
    static s16 pcm[KH1_MVD_SOUND_FRAMES * 2];
    int k;
    (void)p;
    for (k = 0; k < head.pictures && !quit; k++) {
        u32 a = head.data + offs[k], b = head.data + offs[k + 1], first = a >> 11, t0;
        KH1MvdChunk c;
        Chunk *to = NULL;
        int i, s;
        if (b <= a || b > size) break;
        for (;;) { /* a free buffer, and room for its sound */
            lk();
            for (i = 0; i < nchunks && !to; i++) if (chunk[i].state == NONE) to = &chunk[i];
            if (RING - (ring_w - ring_r) < KH1_MVD_MAX_SOUND * KH1_MVD_SOUND_FRAMES) to = NULL;
            ulk();
            if (to || quit) break;
            svcSleepThread(3000000);
        }
        if (quit) break;
        t0 = kh1_n3ds_us();
        s = kh1_cd_image_reader_read(file, lsn + first, ((b + 2047) >> 11) - first, to->buf);
        if (quit) break;
        if (!s || kh1_mvd_chunk(to->buf + (a - (first << 11)), (int)(b - a), &c)) {
            printf("kh1-movie: picture %d cannot be read, the film ends there\n", k);
            failed = k == 0;
            break;
        }
        us_read += kh1_n3ds_us() - t0;
        for (s = 0; s < c.nsound; s++) {
            u32 j, w = ring_w;
            if (c.sound_mode[s] == 1 || kh1_mvd_sound(c.sound[s], c.sound_len[s], c.sound_mode[s], pcm)) continue;
            for (j = 0; j < KH1_MVD_SOUND_FRAMES; j++) memcpy(ring + ((w + j) & (RING - 1)) * 2, pcm + 2 * j, 4);
            __dmb();
            ring_w = w + KH1_MVD_SOUND_FRAMES;
        }
        if (c.picture) {
            lk();
            to->index = k; to->off = (int)(c.picture - to->buf); to->len = c.picture_len; to->state = PENDING;
            ulk();
        }
    }
    read_all = true;
}

/* a decoded picture into a texture: rows from the top, 8 x 8 blocks, as the chip reads them */
static bool convert(const u8 *y, C3D_Tex *t) {
    Y2RU_ConversionParams p;
    u32 w = (u32)head.width, h = (u32)head.height;
    bool ok;
    memset(&p, 0, sizeof p);
    p.input_format = INPUT_YUV420_INDIV_8; p.output_format = OUTPUT_RGB_24; p.rotation = ROTATION_NONE; p.block_alignment = BLOCK_8_BY_8;
    p.input_line_width = (s16)w; p.input_lines = (s16)h; p.standard_coefficient = COEFFICIENT_ITU_R_BT_601_SCALING; p.alpha = 0xFF;
    GSPGPU_FlushDataCache(y, w * h * 3 / 2);
    LightLock_Lock(&y2r);
    ok = R_SUCCEEDED(Y2RU_SetConversionParams(&p)) && R_SUCCEEDED(Y2RU_SetSendingY(y, w * h, (s16)w, 0)) &&
         R_SUCCEEDED(Y2RU_SetSendingU(y + w * h, w * h / 4, (s16)(w / 2), 0)) && R_SUCCEEDED(Y2RU_SetSendingV(y + w * h * 5 / 4, w * h / 4, (s16)(w / 2), 0)) &&
         R_SUCCEEDED(Y2RU_SetReceiving(t->data, w * h * 3, (s16)(w * 8 * 3), (s16)((t->width - w) * 8 * 3)));
    if (ok) {
        svcClearEvent(y2r_end);
        ok = R_SUCCEEDED(Y2RU_StartConversion()) && !svcWaitSynchronization(y2r_end, 300000000);
        if (!ok) Y2RU_StopConversion();
    }
    LightLock_Unlock(&y2r);
    return ok;
}

static void worker(void *p) {
    u8 *y = planes[(int)p];
    while (!quit) {
        Chunk *c = NULL;
        Slot *s = NULL;
        bool late;
        int i, r;
        u32 t0, t1;
        lk();
        for (i = 0; i < nchunks; i++) if (chunk[i].state == PENDING && (!c || chunk[i].index < c->index)) c = &chunk[i];
        if (c) c->state = TAKEN;
        ulk();
        if (!c) {
            if (read_all) break;
            svcSleepThread(1500000);
            continue;
        }
        for (;;) { /* a free texture; not for a picture whose time has gone by (the last is always shown) */
            late = c->index < due() && c->index != head.pictures - 1;
            if (late || quit) break;
            lk();
            for (i = 0; i < nslots && !s; i++) if (slot[i].state == FREE) { s = &slot[i]; s->state = DECODING; }
            ulk();
            if (s) break;
            svcSleepThread(1500000);
        }
        if (!s) {
            lk(); c->state = NONE; n_late += late; ulk();
            continue;
        }
        t0 = kh1_n3ds_us();
        r = kh1_mvd_picture(c->buf + c->off, c->len, head.width, head.height, y, head.width, y + head.width * head.height, y + head.width * head.height * 5 / 4, head.width / 2);
        t1 = kh1_n3ds_us();
        if (!r && !convert(y, &s->t)) r = -9;
        lk();
        us_conv += kh1_n3ds_us() - t1;
        if (r) { if (n_err++ < 5) printf("kh1-movie: picture %d: error %d\n", c->index, r); s->state = FREE; }
        else {
            s->index = c->index; s->state = READY;
            n_dec++; us_dec += t1 - t0;
            if (t1 - t0 > us_max) us_max = t1 - t0;
        }
        c->state = NONE;
        ulk();
    }
}

/* A film's buffers: from the heap, and what that has no room for from the chip's side of the memory.  At the ending the heap is full (the last room, its
 * scene and all that is kept of them): the film was left out there (2026-12-31) */
static void *of_linear[CHUNKS + WORKERS + 2];
static void *film_get(size_t n) {
    void *p = memalign(64, n);
    unsigned i;
    if (p) return p;
    for (i = 0; i < sizeof of_linear / sizeof *of_linear && of_linear[i]; i++) ;
    if (i == sizeof of_linear / sizeof *of_linear) return NULL;
    return of_linear[i] = linearMemAlign(n, 128);
}
static void film_put(void *p) {
    unsigned i;
    if (!p) return;
    for (i = 0; i < sizeof of_linear / sizeof *of_linear; i++) if (of_linear[i] == p) { linearFree(p); of_linear[i] = NULL; return; }
    free(p);
}

static void give_up(void) {
    int i;
    for (i = 0; i < nslots; i++) C3D_TexDelete(&slot[i].t);
    nslots = 0;
    for (i = 0; i < CHUNKS; i++) { film_put(chunk[i].buf); chunk[i].buf = NULL; }
    for (i = 0; i < WORKERS; i++) { film_put(planes[i]); planes[i] = NULL; }
    film_put(offs); offs = NULL;
    film_put(ring); ring = NULL;
    kh1_n3ds_k2_room(false);
    if (file) kh1_cd_image_reader_close(file);
    file = NULL;
}

static Thread left[1 + WORKERS]; /* threads still at it two seconds after the film was closed: a read the card does not answer.  What they use stays until they are done */
static bool left_any(void) {
    int i, n = 0;
    for (i = 0; i < 1 + WORKERS; i++) if (left[i]) { if (threadJoin(left[i], 0)) n++; else { threadFree(left[i]); left[i] = NULL; } }
    return n != 0;
}
static void m_close(void) {
    int i;
    bool all = true;
    if (!is_open) return;
    lk(); playing = false; ulk();
    quit = true;
    for (i = 0; i < 1 + WORKERS; i++) if (th[i]) {
        if (threadJoin(th[i], 2000000000ull)) { left[i] = th[i]; all = false; } /* (not 0: its time was up) */
        else threadFree(th[i]);
        th[i] = NULL;
    }
    kh1_n3ds_quiet(); /* no frame that shows a picture of it is left */
    if (all) give_up();
    else { kh1_n3ds_k2_room(false); printf("kh1-movie: a read of the film is not back yet: its memory is given back later\n"); }
    is_open = false;
    printf("kh1-movie: closed after %.1f s: %lu pictures decoded (%.1f ms each, %.1f at most, colours %.1f), %lu left out, %lu shown, %lu errors; reading %.1f ms a picture\n",
           (kh1_n3ds_us() - t_begin) / 1e6, n_dec, us_dec / 1000.0 / (n_dec ? n_dec : 1), us_max / 1000.0, us_conv / 1000.0 / (n_dec ? n_dec : 1), n_late, n_shown, n_err, us_read / 1000.0 / (n_dec + n_late ? n_dec + n_late : 1));
}

/* the app closes: its threads only (with the HOME Menu on the screen nothing is drawn any more, so nothing can be waited for) */
void kh1_n3ds_movie_stop(void) {
    int i;
    playing = false;
    quit = true;
    for (i = 0; i < 1 + WORKERS; i++) if (th[i]) threadJoin(th[i], 2000000000ull);
}

static int m_open(const char *name) {
    const u32 *e = func_00120190((s32)name);
    u8 *sec = NULL;
    u32 tab, most = 0;
    int i, w = 8, h = 8;
    m_close();
    if (left[0] || left[1] || left[2]) {
        if (left_any()) { printf("kh1-movie: %s is left out: the film before is not done with the card\n", name); return -1; }
        give_up();
    }
    if (!e || (e[1] & 1)) { printf("kh1-movie: %s is not on this disc\n", name); return -1; }
    lsn = e[2]; size = e[3];
    if (!(file = kh1_cd_image_reader_open())) { printf("kh1-movie: the disc image cannot be opened a second time\n"); return -1; }
    sec = malloc(2048);
    if (!sec || !kh1_cd_image_reader_read(file, lsn, 1, sec) || kh1_mvd_header(sec, &head)) { printf("kh1-movie: %s: not a film\n", name); free(sec); give_up(); return -1; }
    free(sec);
    kh1_n3ds_quiet(); /* (before anything is taken here: linearAlloc has no lock, and the drawing thread asks it too) */
    tab = (0x30 + 4u * (u32)(head.pictures + 1) + 2047) >> 11;
    if (!(offs = film_get(tab << 11)) || !kh1_cd_image_reader_read(file, lsn, tab, offs)) { give_up(); return -1; }
    memmove(offs, (u8 *)offs + 0x30, 4u * (u32)(head.pictures + 1));
    for (i = 0; i < head.pictures; i++) if (offs[i + 1] > offs[i] && offs[i + 1] - offs[i] > most) most = offs[i + 1] - offs[i];
    while (w < head.width) w *= 2;
    while (h < head.height) h *= 2;
    if (getenv("KH1_N3DS_RACE")) { /* a test's: as many turns at the memory's list as a hundred films (draw.c spare) */
        const u32 was = linearSpaceFree();
        void *p[8];
        int k;
        for (k = 0; k < 6000; k++) { for (i = 0; i < 8; i++) p[i] = linearAlloc(512 + 256 * i); for (i = 0; i < 8; i++) linearFree(p[(i * 5) & 7]); }
        printf("kh1-movie: race: linear free %lu before, %lu after\n", was, (u32)linearSpaceFree());
        fflush(stdout);
    }
    kh1_n3ds_k2_room(true); /* (the pause's place, before all that is taken here: pad.c) */
    ring = film_get(RING * 4);
    for (i = 0; i < WORKERS; i++) planes[i] = film_get((size_t)(head.width * head.height * 3 / 2));
    for (nchunks = 0; nchunks < CHUNKS; nchunks++) {
        const u32 each = ((most + 2047) & ~2047u) + 2048;
        if (nchunks >= 6) { void *spare = malloc(1024 * 1024); free(spare); if (!spare) break; } /* (a megabyte in one piece stays the game's) */
        if (!(chunk[nchunks].buf = film_get(each))) break;
        chunk[nchunks].state = NONE;
    }
    for (nslots = 0; nslots < SLOTS; nslots++) {
        Slot *s = &slot[nslots];
        if (!gpu_make_texture(&s->t, (unsigned)w, (unsigned)h, ((unsigned)head.height + 7) & ~7u, nslots < 4)) break;
        s->state = FREE;
    }
    if (!most || most > 1u << 20 || !ring || nchunks < 6 || !planes[WORKERS - 1] || nslots < 3) {
        printf("kh1-movie: %s: no memory (%d textures, %d read ahead, ring %d, planes %d)\n", name, nslots, nchunks, ring != NULL, planes[WORKERS - 1] != NULL);
        give_up();
        return -1;
    }
    quit = failed = read_all = paused = false;
    ring_w = ring_r = fade_n = 0;
    n_dec = n_err = n_late = n_shown = us_dec = us_max = us_conv = us_read = 0;
    current = -1;
    is_open = true;
    printf("kh1-movie: %s: %d x %d, %d pictures (%d s), %lu KiB the largest, %d textures, %d read ahead\n", name, head.width, head.height, head.pictures, head.pictures / KH1_MVD_FPS, most >> 10, nslots, nchunks);
    return 0;
}

static int m_ready(void) { return failed ? -1 : 1; }

static void m_start(void) {
    s32 prio = 0x30;
    int i;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    t_begin = t_heard = kh1_n3ds_us();
    th[0] = threadCreate(reader, NULL, 32 * 1024, prio + 1, 2, false);
    for (i = 0; i < WORKERS; i++) th[1 + i] = threadCreate(worker, (void *)i, 32 * 1024, prio + 2, i ? 0 : 2, false);
    if (!th[0] || !(th[1] || th[2])) { printf("kh1-movie: its threads do not start\n"); failed = true; }
    lk(); playing = true; ulk();
}

static void m_pause(int on) { t_heard = kh1_n3ds_us(); paused = on != 0; }
static void m_fade(int frames) { fade_t = kh1_n3ds_us(); fade_n = (u32)(frames > 0 ? frames : 1); }

static int m_poll(unsigned *ms, unsigned *len) {
    int i;
    bool busy = false;
    if (!is_open || failed) return 1;
    { /* the HOME Menu was there: no time of the film's went by */
        static u32 last;
        const u32 now = kh1_n3ds_us();
        if (now - last > 1000000u) t_heard = now;
        last = now;
    }
    *len = (unsigned)((u64)head.pictures * 1000 / KH1_MVD_FPS);
    *ms = (unsigned)((u64)due() * 1000 / KH1_MVD_FPS);
    lk();
    for (i = 0; i < nslots; i++) busy |= slot[i].state == READY || slot[i].state == DECODING;
    for (i = 0; i < nchunks; i++) busy |= chunk[i].state != NONE;
    ulk();
    {   /* every ten seconds: how it goes */
        static u32 said;
        if (n_dec && kh1_n3ds_us() - said >= 10000000u) {
            said = kh1_n3ds_us();
            printf("kh1-movie: picture %d: %lu decoded (%.1f ms each, %.1f at most, colours %.1f), %lu shown, %lu left out; reading %.1f ms a picture\n", due(), n_dec, us_dec / 1000.0 / n_dec, us_max / 1000.0, us_conv / 1000.0 / n_dec, n_shown, n_late, us_read / 1000.0 / (n_dec + n_late));
            fflush(stdout);
        }
    }
    if (read_all && !busy && due() >= head.pictures - 1) return 1;
    if (!paused && kh1_n3ds_us() - t_heard > 5000000u) { printf("kh1-movie: no sound for 5 s at picture %d, ended\n", due()); return 1; }
    return 0;
}

/* render.c, with each frame: the picture due, or none; *w, *h: its size in the texture.  *news: another than last time */
void *kh1_n3ds_movie_picture(unsigned *w, unsigned *h, bool *news) {
    int i, best = -1, d;
    *news = false;
    if (!playing) return NULL;
    d = due();
    lk();
    for (i = 0; i < nslots; i++) {
        Slot *s = &slot[i];
        if (s->state == RETIRED) s->state = FREE; /* (every frame ends with dq_begun: the one that showed it is off the chip) */
        if ((s->state == READY || s->state == SHOWN) && s->index <= d && (best < 0 || s->index > slot[best].index)) best = i;
    }
    if (best >= 0 && best != current) {
        for (i = 0; i < nslots; i++)
            if (i != best && (slot[i].state == SHOWN || (slot[i].state == READY && slot[i].index < slot[best].index))) slot[i].state = RETIRED;
        slot[best].state = SHOWN;
        current = best;
        n_shown++;
        *news = true;
    }
    ulk();
    *w = (unsigned)head.width; *h = (unsigned)head.height;
    return current >= 0 ? &slot[current].t : NULL;
}

bool kh1_n3ds_movie_on(void) { return playing; }

static const KH1MoviePlayer player = { m_open, m_ready, m_start, m_pause, m_fade, m_poll, m_close };
void kh1_n3ds_movie_init(void) {
    LightLock_Init(&lock);
    LightLock_Init(&y2r);
    if (R_FAILED(y2rInit()) || R_FAILED(Y2RU_SetTransferEndInterrupt(true)) || R_FAILED(Y2RU_GetTransferEndEvent(&y2r_end))) { printf("kh1-movie: no colour converter: the films are left out\n"); return; }
    kh1_movie_player = &player;
}
