/* What the console itself takes: a picture of the game drawn over and over, each time without one of the graphics chip's jobs, and the
 * memory's speed as the processor sees it.  The pictures are written by a test run of the port (host/n3ds/draw.c, KH1_N3DS_CHIPDUMP) from
 * the player's own disc; none is in this program.
 *
 * It reads /3ds/kh1/chip/chip_*.bin and writes /3ds/kh1/chip/log.txt.  A way of drawing may stop the chip for good: the step in hand is
 * on the card before the chip gets it (step.txt), so the next start names it and goes on after it. */
#include <3ds.h>
#include <dirent.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../gpu.h"

#define DIR_CHIP "sdmc:/3ds/kh1/chip"
u32 __ctru_linear_heap_size = 34 * 1024 * 1024;
u32 __stacksize__ = 64 * 1024;
volatile uint32_t kh1_n3ds_phase;
int kh1_n3ds_idle(int core) { (void)core; return 0; }
unsigned kh1_n3ds_us(void) { return (unsigned)(svcGetSystemTick() / 268); }

static FILE *lg;
static void say(const char *f, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *f, ...) {
    va_list a;
    va_start(a, f);
    if (lg) { vfprintf(lg, f, a); fflush(lg); }
    va_end(a);
}

/* ---- the steps ---- */
static unsigned step_n, step_skip, done_n, all_n;
static bool begin_step(const char *what) { /* false: this one was reached before, or stopped the chip */
    char s[96];
    FILE *f;
    step_n++;
    if (step_n <= step_skip) return false;
    f = fopen(DIR_CHIP "/step.txt", "w");
    snprintf(s, sizeof s, "%u %s", step_n, what);
    if (f) { fputs(s, f); fclose(f); }
    done_n++;
    printf("\x1b[5;0HStep %u of about %u\x1b[K\n%-39.39s\n", step_n, all_n, what);
    return true;
}
static void end_steps(void) { remove(DIR_CHIP "/step.txt"); }

/* ---- the processor and the memory ---- */
static u32 *mem_buf;
#define MEM (8u << 20)
static float chase(u32 bytes, unsigned loads) { /* ns a load that waits for the one before: a random walk over lines of 32 bytes */
    u32 n = bytes / 32, i, x = 1;
    u64 t;
    volatile u32 sink;
    /* a full cycle through the lines (a linear congruence over a power of two) */
    for (i = 0; i < n; i++) mem_buf[i * 8] = ((i * 5 + 1) * 2654435761u % n) & (n - 1);
    for (i = 0; i < n; i++) mem_buf[i * 8] = (i * 1664525u + 1013904223u) & (n - 1);
    for (i = 0; i < n && i < 65536; i++) x = mem_buf[x * 8];
    t = svcGetSystemTick();
    for (i = 0; i < loads; i += 8) {
        x = mem_buf[x * 8]; x = mem_buf[x * 8]; x = mem_buf[x * 8]; x = mem_buf[x * 8];
        x = mem_buf[x * 8]; x = mem_buf[x * 8]; x = mem_buf[x * 8]; x = mem_buf[x * 8];
    }
    t = svcGetSystemTick() - t;
    sink = x; (void)sink;
    return (float)t / (float)SYSCLOCK_ARM11 * 1e9f / (float)loads;
}
static float read_mb(void) { /* MB a second read in order */
    u32 i, s = 0;
    u64 t = svcGetSystemTick();
    volatile u32 sink;
    for (i = 0; i < MEM / 4; i += 8) s += mem_buf[i] + mem_buf[i + 1] + mem_buf[i + 2] + mem_buf[i + 3] + mem_buf[i + 4] + mem_buf[i + 5] + mem_buf[i + 6] + mem_buf[i + 7];
    t = svcGetSystemTick() - t;
    sink = s; (void)sink;
    return (float)MEM / 1048576.0f / ((float)t / (float)SYSCLOCK_ARM11);
}
static float copy_mb(void) {
    u64 t = svcGetSystemTick();
    memcpy(mem_buf, mem_buf + MEM / 8, MEM / 2);
    t = svcGetSystemTick() - t;
    return (float)(MEM / 2) / 1048576.0f / ((float)t / (float)SYSCLOCK_ARM11);
}
static float fill_mb(void) {
    u64 t = svcGetSystemTick();
    memset(mem_buf, 1, MEM);
    t = svcGetSystemTick() - t;
    return (float)MEM / 1048576.0f / ((float)t / (float)SYSCLOCK_ARM11);
}
static void memory(const char *when) {
    static const u16 kb[] = { 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192 };
    unsigned i;
    say("memory, %s: ns a load:", when);
    for (i = 0; i < sizeof kb / sizeof *kb; i++) say(" %uK %.1f", kb[i], chase((u32)kb[i] << 10, 100000));
    say("; MB a second: read %.0f, copy %.0f, fill %.0f\n", read_mb(), copy_mb(), fill_mb());
}

/* other cores that read memory as hard as they can */
static volatile bool hammer_on, hammer_stop;
static u32 *hammer_buf[2];
static volatile u32 hammer_rounds[2];
static void hammer(void *a) {
    int k = (int)(intptr_t)a;
    volatile u32 sink;
    while (!hammer_stop) {
        u32 i, s = 0;
        if (!hammer_on) { svcSleepThread(1000000); continue; }
        for (i = 0; i < (2u << 20) / 4; i += 8) s += hammer_buf[k][i];
        sink = s; (void)sink;
        hammer_rounds[k]++;
        if (k == 1) svcSleepThread(1000); /* (core 1 is the system's too) */
    }
}
static LightEvent ping, pong;
static void ponger(void *a) { (void)a; for (;;) { LightEvent_Wait(&ping); if (hammer_stop) return; LightEvent_Signal(&pong); } }

/* ---- a picture ---- */
static u8 *data;
static long bytes;
typedef struct { unsigned kind; Kf3Draw d; int pal; unsigned mlo, by; u32 byc; const float *mats; void *verts; void *vidx; void *lverts; u16 *lidx; u32 nv, ni; u32 a[8]; const void *p; } Rec;
static Rec *recs;
static unsigned nrecs;
static bool load(const char *name) {
    char path[128];
    FILE *f;
    long p;
    snprintf(path, sizeof path, DIR_CHIP "/%s", name);
    if (!(f = fopen(path, "rb"))) return false;
    fseek(f, 0, SEEK_END);
    bytes = ftell(f);
    rewind(f);
    free(data);
    data = malloc((size_t)bytes + 16);
    if (!data || fread(data, 1, (size_t)bytes, f) != (size_t)bytes) { fclose(f); say("%s: %ld KiB: cannot be read\n", name, bytes >> 10); return false; }
    fclose(f);
    nrecs = 0;
    recs = calloc(4096, sizeof *recs);
    for (p = 4; p + 8 <= bytes && nrecs < 4096;) {
        const u32 *h = (const u32 *)(data + p);
        const u8 *q = data + p + 8;
        Rec *r = &recs[nrecs];
        p += 8 + (long)((h[1] + 3) & ~3u);
        r->kind = h[0];
        if (h[0] == 1) { const u32 *w = (const u32 *)q; gpu_source(w[0], w[1], w[2], w[3], w[4] != 0, w + 5); continue; }
        if (h[0] == 2 || h[0] == 3 || h[0] == 6) { memcpy(r->a, q, h[1] < 32 ? h[1] : 32); r->p = q; nrecs++; continue; }
        if (h[0] == 4 || h[0] == 5) {
            const u32 *w = (const u32 *)(q + sizeof(Kf3Draw));
            u32 nm;
            memcpy(&r->d, q, sizeof r->d);
            r->pal = (int)w[0]; r->mlo = w[1]; nm = w[2]; r->by = w[3]; r->byc = w[4]; r->nv = w[5]; r->ni = w[6];
            r->mats = (const float *)(w + 7);
            r->verts = (void *)(w + 7 + nm * 16);
            r->lverts = linearMemAlign(r->nv * r->d.stride, 32);
            if (!r->lverts) { say("%s: no graphics memory at draw %u\n", name, nrecs); return false; }
            memcpy(r->lverts, r->verts, r->nv * r->d.stride);
            GSPGPU_FlushDataCache(r->lverts, r->nv * r->d.stride);
            if (r->ni) {
                r->lidx = linearMemAlign(r->ni * 2, 32);
                memcpy(r->lidx, (u8 *)r->verts + r->nv * r->d.stride, r->ni * 2);
                GSPGPU_FlushDataCache(r->lidx, r->ni * 2);
            }
            nrecs++;
        }
    }
    say("%s: %ld KiB, %u orders, linear free %lu KiB\n", name, bytes >> 10, nrecs, (unsigned long)linearSpaceFree() >> 10);
    return true;
}
static void unload(void) {
    unsigned i;
    gpu_wait();
    for (i = 0; i < nrecs; i++) { linearFree(recs[i].lverts); linearFree(recs[i].lidx); }
    free(recs);
    recs = NULL;
    nrecs = 0;
    gpu_sources_clear();
}
static bool vram_verts;
static void draw(void) {
    unsigned i;
    bool there = false;
    for (i = 0; i < nrecs; i++) {
        Rec *r = &recs[i];
        if (r->kind == 2) gpu_palette(r->a[0], (const uint32_t *)r->p + 1);
        else if (r->kind == 3) there = gpu_target(r->a[0], r->a[1], r->a[2], r->a[3], r->a[4] != 0);
        else if (!there) continue;
        else if (r->kind == 4) gpu_draw(&r->d, r->pal, r->mats, r->lverts);
        else if (r->kind == 5) gpu_draw_kept(&r->d, r->pal, r->mats, r->mlo, r->lverts, r->lidx, r->by, r->byc, 0);
        else if (r->kind == 6) { const float *g = (const float *)r->a; gpu_blit((int)r->a[0], g[1], g[2], g[3], g[4], (int)r->a[5], g[6], g[7]); }
    }
}
static bool measure(const char *name, const char *what, int trial) {
    char s[96];
    float chip = 0;
    u64 cpu = 0;
    int i;
    GpuStats now = { 0 };
    snprintf(s, sizeof s, "%s: %s", name, what);
    if (!begin_step(s)) return true;
    gpu_trying = true;
    gpu_trial = trial;
    for (i = 0; i < 24; i++) {
        u64 t;
        if (!gpu_frame_begin(false)) { say("%s: THE CHIP STOPPED\n", s); return false; }
        if (i > 4) chip += gpu_ms();
        t = svcGetSystemTick();
        draw();
        gpu_frame_end(trial == TRIAL_NONE, 0x808080);
        if (i > 3 && i < 23) cpu += svcGetSystemTick() - t;
        now = gpu_stats;
    }
    if (!gpu_frame_begin(false)) { say("%s: THE CHIP STOPPED\n", s); return false; }
    gpu_frame_end(false, 0x808080);
    say("%-46s chip %6.2f ms, given in %6.2f ms, %u triangles, %u draws, %u skipped, textures %u + %u KiB\n", s, chip / 19, (float)cpu / 19 / (SYSCLOCK_ARM11 / 1000.0f), now.tris, now.draws, now.skipped,
        now.tex_kib, now.vram_kib);
    gpu_trial = TRIAL_NONE;
    return true;
}

static char names[8][40];
static int by_name(const void *a, const void *b) { return strcmp(a, b); }
int main(void) {
    static const struct { const char *what; int trial; } way[] = {
        { "as it is", TRIAL_NONE }, { "corners only, nothing filled", TRIAL_FLAT }, { "a triangle a draw", TRIAL_ONE_TRIANGLE }, { "no textures", TRIAL_NO_TEXTURES },
        { "nearest texels", TRIAL_NEAREST }, { "no blend between texture sizes", TRIAL_BILINEAR }, { "no blending", TRIAL_NO_BLENDING }, { "no depth or alpha tests", TRIAL_NO_TESTS },
        { "no fog", TRIAL_NO_FOG }, { "as it is again", TRIAL_NONE },
    };
    DIR *d;
    struct dirent *e;
    FILE *f;
    int nnames = 0, i;
    unsigned k, stopped = 0;
    char was[96] = "";
    osSetSpeedupEnable(true);
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, NULL);
    mkdir("sdmc:/3ds/kh1", 0777);
    mkdir(DIR_CHIP, 0777);
    if ((f = fopen(DIR_CHIP "/step.txt", "r"))) { if (fgets(was, sizeof was, f)) stopped = (unsigned)atoi(was); fclose(f); }
    lg = fopen(DIR_CHIP "/log.txt", stopped ? "a" : "w");
    step_skip = stopped;
    if (stopped) say("THE LAST RUN ENDED IN STEP %s: left out, on with the next\n", was);
    else say("KH1 3DS chip test 1\n");
    printf("KH1 3DS: chip test\n\nThis takes about two minutes.\n%s", stopped ? "Going on after the step that stopped." : "");
    if ((d = opendir(DIR_CHIP))) {
        while ((e = readdir(d)) && nnames < 8) if (!strncmp(e->d_name, "chip_", 5) && strlen(e->d_name) < 40) strcpy(names[nnames++], e->d_name);
        closedir(d);
        qsort(names, (size_t)nnames, sizeof names[0], by_name);
    }
    all_n = 6 + (unsigned)nnames * (sizeof way / sizeof *way + 3);
    if (!gpu_init()) { printf("The graphics chip could not start.\n"); say("gpu_init failed\n"); nnames = 0; }
    mem_buf = memalign(4096, MEM);
    for (i = 0; i < 2; i++) hammer_buf[i] = memalign(4096, 2u << 20);
    APT_SetAppCpuTimeLimit(80);
    if (mem_buf && begin_step("the memory, alone")) memory("alone");
    if (hammer_buf[1]) {
        threadCreate(hammer, (void *)0, 4096, 0x31, 2, true);
        threadCreate(hammer, (void *)1, 4096, 0x31, 1, true);
        if (begin_step("the memory, two other cores reading")) { hammer_on = true; svcSleepThread(5000000); memory("two other cores reading"); hammer_on = false; }
    }
    if (begin_step("small costs")) {
        u64 t = svcGetSystemTick();
        LightEvent_Init(&ping, RESET_ONESHOT);
        LightEvent_Init(&pong, RESET_ONESHOT);
        for (i = 0; i < 10000; i++) svcGetSystemTick();
        say("a clock read %.0f ns;", (float)(svcGetSystemTick() - t) / SYSCLOCK_ARM11 * 1e9f / 10000);
        threadCreate(ponger, NULL, 4096, 0x20, 2, true);
        svcSleepThread(2000000);
        t = svcGetSystemTick();
        for (i = 0; i < 1000; i++) { LightEvent_Signal(&ping); LightEvent_Wait(&pong); }
        say(" another core woken and its answer %.1f us;", (float)(svcGetSystemTick() - t) / SYSCLOCK_ARM11 * 1e6f / 1000);
        for (k = 64; k <= 1u << 20; k *= 16) {
            t = svcGetSystemTick();
            for (i = 0; i < 50; i++) GSPGPU_FlushDataCache(mem_buf, k);
            say(" a flush of %u bytes %.1f us;", k, (float)(svcGetSystemTick() - t) / SYSCLOCK_ARM11 * 1e6f / 50);
        }
        say("\n");
    }
    for (i = 0; i < nnames && !gpu_stopped; i++) {
        if (step_n + sizeof way / sizeof *way + 3 <= step_skip) { step_n += sizeof way / sizeof *way + 3; continue; }
        if (!load(names[i])) { step_n += sizeof way / sizeof *way + 3; continue; }
        for (k = 0; k < sizeof way / sizeof *way && !gpu_stopped; k++) if (!measure(names[i], way[k].what, way[k].trial)) break;
        if (!gpu_stopped) { hammer_on = true; measure(names[i], "two other cores reading memory", TRIAL_NONE); hammer_on = false; }
        else step_n++;
        if (!gpu_stopped && mem_buf && begin_step("the memory, the chip drawing")) { /* the processor's speed while the chip works */
            float a = 0;
            unsigned n = 0;
            while (n < 30 && gpu_frame_begin(false)) { draw(); gpu_frame_end(false, 0x808080); a += chase(MEM, 20000); n++; }
            say("%s: a load from 8 MB while the chip draws: %.1f ns\n", names[i], a / (float)(n ? n : 1));
        } else if (gpu_stopped) step_n++;
        if (!gpu_stopped && begin_step("smaller textures")) { step_n--; gpu_tex_drop = 1; unload(); if (load(names[i])) measure(names[i], "textures at half size", TRIAL_NONE); gpu_tex_drop = 0; }
        if (!gpu_stopped) unload();
    }
    if (gpu_stopped) printf("\x1b[2J\x1b[2;0HThe graphics chip stopped in one step.\nThat is a result too.\n\nHold POWER to turn the console off,\nthen start this test once more: it goes\non after that step.\n");
    else { end_steps(); say("finished: %u steps\n", done_n); printf("\x1b[2J\x1b[2;0HFinished. Thank you!\n\nPress START to close.\n"); }
    hammer_stop = true;
    LightEvent_Signal(&ping);
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gspWaitForVBlank(); }
    if (lg) fclose(lg);
    if (!gpu_stopped) gpu_exit();
    gfxExit();
    return 0;
}
