/* Shows frames captured from the game (tools/n3ds/framedump.c) with the port's 3DS renderer, and times it.
 *
 * It reads /3ds/kh1/frames/frame_NNNNN.kf3 from the SD card (the player's own disc's data; none is in this program).
 * Left / right: another frame.  X: smaller textures on or off.  START: close.  /3ds/kh1/view.txt present: each frame's
 * picture is written beside it as view_NNNNN.ppm, then the app closes (the emulator check). */
#include <3ds.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../gpu.h"

#define DIR_FRAMES "sdmc:/3ds/kh1/frames"
u32 __ctru_linear_heap_size = 30 * 1024 * 1024; /* the rest is for the frame as read, about 25 MB */
u32 __stacksize__ = 64 * 1024;

static char names[32][32];
static int nnames, at;
static u8 *data;
static long bytes;
static FILE *lg;

static void say(const char *f, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *f, ...) {
    va_list a;
    va_start(a, f);
    if (lg) { vfprintf(lg, f, a); fflush(lg); }
    va_end(a);
}

static int by_name(const void *a, const void *b) { return strcmp(a, b); }

static bool load(int i) {
    char path[96];
    u64 t0 = osGetTime();
    FILE *f;
    long p;
    int ok = 0;
    snprintf(path, sizeof path, DIR_FRAMES "/%s", names[i]);
    gpu_sources_clear();
    free(data);
    data = NULL;
    if (!(f = fopen(path, "rb"))) return false;
    fseek(f, 0, SEEK_END);
    bytes = ftell(f);
    rewind(f);
    if ((data = malloc((size_t)bytes + 16))) ok = fread(data, 1, (size_t)bytes, f) == (size_t)bytes;
    fclose(f);
    if (!ok) { say("view: %s: %ld KiB: %s\n", names[i], bytes >> 10, data ? "cannot be read" : "no memory"); return false; }
    for (p = 0; p + 8 <= bytes; p += 8 + (long)*(u32 *)(data + p + 4)) {
        const u32 *w = (const u32 *)(data + p + 8);
        if (!memcmp(data + p, "TEXR", 4)) gpu_source(w[0], w[1], w[2], GPU_SRC_RGBA8, w[3] != 0, w + 4);
    }
    say("view: %s: %ld KiB read in %llu ms\n", names[i], bytes >> 10, osGetTime() - t0);
    return true;
}

/* the first picture is built up a few shapes at a time, so that a chip that stops says at which */
static unsigned most = ~0u, total;
static void draw(void) {
    long p;
    unsigned n = 0;
    bool on = false, first = true;
    for (p = 0; p + 8 <= bytes; p += 8 + (long)*(u32 *)(data + p + 4)) {
        const u32 *w = (const u32 *)(data + p + 8);
        if (!memcmp(data + p, "SCEN", 4)) {
            bool main_rt = w[1] == KF3_RT_MAIN;
            on = gpu_target(w[0], w[1], w[2], w[3], main_rt ? first : !w[5]);
            if (main_rt) first = false;
        } else if (on && !memcmp(data + p, "DRAW", 4)) {
            if (n++ >= most) continue;
            const Kf3Draw *d = (const Kf3Draw *)w;
            const float *m = (const float *)(d + 1);
            gpu_draw(d, -1, m, m + d->nmat * 16);
        }
    }
    total = n;
}

static void stopped(unsigned was) {
    long p;
    unsigned n = 0;
    printf("\x1b[2J\x1b[2;0HThe graphics chip stopped.\n\nIt drew %u shapes and froze before %u.\n\nPlease send a photo of this screen.\n\nHold POWER to turn the console off.\n", was, most);
    say("view: STOPPED: %u shapes drawn, not %u (of %u)\n", was, most, total);
    for (p = 0; p + 8 <= bytes; p += 8 + (long)*(u32 *)(data + p + 4)) {
        const Kf3Draw *d = (const Kf3Draw *)(data + p + 8);
        const u8 *k = (const u8 *)&d->pipe;
        if (!memcmp(data + p, "SCEN", 4)) say("view: target %lu kind %lu\n", *(u32 *)(data + p + 8), *(u32 *)(data + p + 12));
        if (memcmp(data + p, "DRAW", 4) || n++ < was || n > most) continue;
        say("view: shape %u: vert %lu, %lu vertices, %lu matrices, tex %ld src %u, pipe", n, d->vert, d->nv, d->nmat, d->tex, d->src);
        for (unsigned i = 0; i < sizeof d->pipe; i++) say(" %u", k[i]);
        say("\n");
    }
    for (int i = 0; i < 600 && aptMainLoop(); i++) gspWaitForVBlank();
}

/* 0 shapes (only the screen's own copy), 1, 2 ... 8, then 8 more at a time; false when the chip stopped */
static bool build_up(void) {
    unsigned was = 0;
    for (most = 0;; most += most < 8 ? 1 : 8) {
        printf("\x1b[6;0HDrawing %u shapes...   ", most);
        say("view: %u shapes\n", most); /* on the card before the chip gets them */
        for (int i = 0; i < 2; i++) {
            if (!gpu_frame_begin(true)) { stopped(was); return false; }
            draw();
            gpu_frame_end(true, 0x808080);
        }
        if (!gpu_frame_begin(true)) { stopped(was); return false; }
        gpu_frame_end(false, 0x808080);
        was = most;
        if (most >= total) break;
    }
    most = ~0u;
    printf("\x1b[2J");
    return true;
}

static void keep(void) {
    char path[96];
    snprintf(path, sizeof path, "sdmc:/3ds/kh1/view_%.5s%s.ppm", names[at] + 6, gpu_tex_drop ? "s" : "");
    say("view: %s %s\n", gpu_keep(path) ? "kept" : "could not keep", path);
}

volatile uint32_t kh1_n3ds_phase;
int main(void) {
    DIR *d;
    struct dirent *e;
    struct stat st;
    bool check;
    float gpu = 0, cpu = 0;
    u64 t0, busy = 0;
    unsigned n = 0;
    osSetSpeedupEnable(true);
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, NULL);
    remove("sdmc:/3ds/kh1/view_log_before.txt"); /* the run before's log is kept: it may be the one that stopped */
    rename("sdmc:/3ds/kh1/view_log.txt", "sdmc:/3ds/kh1/view_log_before.txt");
    { FILE *q = fopen("sdmc:/3ds/kh1/view_slow", "rb"); if (q) { gpu_slow = 1; fclose(q); } } /* (a test) */
    lg = fopen("sdmc:/3ds/kh1/view_log.txt", "w");
    printf("KH1 3DS: graphics test 3\n\nLooking for the scenes...\n");
    if ((d = opendir(DIR_FRAMES))) {
        while ((e = readdir(d)) && nnames < 32)
            if (!strncmp(e->d_name, "frame_", 6) && strlen(e->d_name) == 15) strcpy(names[nnames++], e->d_name);
        closedir(d);
        qsort(names, (size_t)nnames, sizeof names[0], by_name);
    }
    check = !stat("sdmc:/3ds/kh1/view.txt", &st);
    if (!gpu_init()) { printf("The graphics chip could not start.\n"); say("view: gpu_init failed\n"); nnames = 0; }
    else if (!nnames) printf("No frames in /3ds/kh1/frames.\nCopy the frames folder to the SD card.\n");
    else if (printf("\x1b[4;0HReading a scene, about 3 seconds...\n"), !load(at)) { printf("%s could not be read.\n", names[at]); nnames = 0; }
    say("view: %d frames, linear free %lu KiB\n", nnames, (unsigned long)linearSpaceFree() >> 10);
    if (nnames && !build_up()) return 1;
    t0 = osGetTime();
    while (aptMainLoop()) {
        u32 k;
        int go = 0;
        hidScanInput();
        k = hidKeysDown();
        if (k & KEY_START) break;
        if (!nnames) { gspWaitForVBlank(); continue; }
        if (k & KEY_X) { gpu_tex_drop = !gpu_tex_drop; go = nnames; }
        if (k & KEY_DRIGHT) go = 1;
        if (k & KEY_DLEFT) go = nnames - 1;
        if (check && n == 40) {
            keep();
            if (gpu_tex_drop) break; /* one frame more with the smaller textures, then the end */
            if (at + 1 == nnames) gpu_tex_drop = 1;
            go = 1;
        }
        if (go) {
            gpu_wait();
            at = (at + go) % nnames;
            if (!load(at)) { nnames = 0; continue; }
            n = 0; gpu = cpu = 0; busy = 0; t0 = osGetTime();
        }
        if (gpu_stopped) { most = total; stopped(0); return 1; }
        if (gpu_frame_begin(true)) {
            u64 a = svcGetSystemTick();
            draw();
            gpu_frame_end(true, 0x808080);
            busy += svcGetSystemTick() - a;
            n++;
            gpu += gpu_ms();
        }
        if (n == 2) { t0 = osGetTime(); busy = 0; gpu = 0; } /* the first two make the textures */
        if (n > 2 && n % 30 == 0) {
            float c = (float)(n - 2);
            cpu = (float)busy / c / (SYSCLOCK_ARM11 / 1000.0f);
            printf("\x1b[2;0H%-24s %d of %d\n\nPictures a second %6.1f\nGraphics chip     %6.2f ms\nProcessor         %6.2f ms\n\n"
                   "%u triangles, %u draws    \n%u textures, %u KiB    \n%u not drawn yet    \nSmaller textures: %s \n\n"
                   "Left / right  another frame\nX             smaller textures\nSTART         close\n",
                   names[at], at + 1, nnames, c * 1000.0f / (float)(osGetTime() - t0), gpu / c, cpu, gpu_stats.tris, gpu_stats.batches, gpu_stats.textures,
                   gpu_stats.tex_kib, gpu_stats.skipped, gpu_tex_drop ? "on" : "off");
            if (n == 30 || n % 300 == 0)
                say("view: %s: %.1f pictures a second, chip %.2f ms, processor %.2f ms, %u triangles, %u draws in %u batches, %u textures %u KiB, %u skipped, "
                    "command buffer %.0f%%, linear free %lu KiB, half textures %d\n", names[at], c * 1000.0f / (float)(osGetTime() - t0), gpu / c, cpu,
                    gpu_stats.tris, gpu_stats.draws, gpu_stats.batches, gpu_stats.textures, gpu_stats.tex_kib, gpu_stats.skipped,
                    gpu_stats.cmdbuf * 100, (unsigned long)linearSpaceFree() >> 10, gpu_tex_drop);
        }
    }
    say("view: closing\n");
    if (lg) fclose(lg);
    gpu_exit();
    gfxExit();
    return 0;
}
