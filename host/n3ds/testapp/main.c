/* KH1 3DS test app: checks what the port needs from a New 3DS / New 2DS XL before the game goes in: the memory the
 * console grants, the 804 MHz mode, the extra core, the SD card's speed, the user's own disc image, and every button.
 * It holds no game data.  Everything it finds goes to sdmc:/3ds/kh1/test-log.txt. */
#include <3ds.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "sha256.h"

#define MIB (1024u * 1024u)
#define SECTOR 2048u
#define ISO_PATH "/3ds/kh1/kh1.iso"
#define LOG_PATH "sdmc:/3ds/kh1/test-log.txt"

static PrintConsole top, bottom;
static char log_buf[24 * 1024];
static size_t log_len;
static int n_pass, n_fail, n_skip;

static void vlogf(const char *fmt, va_list ap) {
    int n = vsnprintf(log_buf + log_len, sizeof log_buf - log_len, fmt, ap);
    if (n > 0) log_len += (size_t)n < sizeof log_buf - log_len ? (size_t)n : sizeof log_buf - log_len - 1;
}
/* to the log only */
static void logf_(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vlogf(fmt, ap);
    va_end(ap);
}
static bool log_save(void) {
    FILE *f = fopen(LOG_PATH, "w");
    if (!f) return false;
    bool ok = fwrite(log_buf, 1, log_len, f) == log_len;
    return fclose(f) == 0 && ok;
}

enum { FAIL, PASS, SKIP };
/* one line on the top screen (50 columns) and in the log */
static void result(int r, const char *name, const char *fmt, ...) {
    static const char *const tag[] = {"\x1b[31mFAIL\x1b[0m", "\x1b[32mPASS\x1b[0m", "\x1b[33mSKIP\x1b[0m"}, *const plain[] = {"FAIL", "PASS", "SKIP"};
    char text[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    *(r == PASS ? &n_pass : r == FAIL ? &n_fail : &n_skip) += 1;
    printf("%s %-10s%.34s\n", tag[r], name, text); /* 4 + 1 + 10 + 34: under the 50 columns */
    logf_("%s  %-10s %s\n", plain[r], name, text);
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
}
static double ms_of(u64 ticks) { return (double)ticks * 1000.0 / SYSCLOCK_ARM11; }

/* ---- memory ---- */
static bool check_memory(void) {
    u32 region = osGetMemRegionSize(MEMREGION_APPLICATION);
    size_t lo = 0, hi = 128u * MIB;
    while (hi - lo > MIB / 4) { /* the largest single block */
        size_t mid = lo + (hi - lo) / 2;
        void *volatile p = malloc(mid); /* volatile: gcc drops an unused malloc / free pair and takes it as granted */
        if (p) lo = mid; else hi = mid;
        free(p);
    }
    logf_("memory: layout %u, application region %lu bytes, heap %lu, linear heap %lu, linear free %lu, vram free %lu, largest block %u\n",
          (unsigned)OS_KernelConfig->app_memtype, region, envGetHeapSize(), envGetLinearHeapSize(), linearSpaceFree(), vramSpaceFree(), (unsigned)lo);
    result(region >= 124u * MIB ? PASS : FAIL, "Memory", "%lu MB for the app (need 124)", region / MIB);
    /* really use it: a block can be granted and still fault */
    size_t want = lo > 2 * MIB ? lo - MIB : 0;
    u32 *p = want ? malloc(want) : NULL;
    bool ok = p != NULL;
    size_t n = want / 4;
    for (size_t i = 0; ok && i < n; i += 256) p[i] = (u32)i ^ 0x4B483144u;
    for (size_t i = 0; ok && i < n; i += 256) ok = p[i] == ((u32)i ^ 0x4B483144u);
    free(p);
    result(ok && lo >= 60u * MIB ? PASS : FAIL, "One block", "%u MB in one piece, written", (unsigned)(want / MIB));
    return region >= 124u * MIB;
}

/* ---- processor ---- */
static u64 __attribute__((noinline)) spin(void) {
    volatile float out;
    float a = 1.0f;
    u32 x = 1;
    u64 t = svcGetSystemTick();
    for (int i = 0; i < 2000000; i++) {
        a = a * 1.0000001f + 0.5f;
        x = x * 1664525u + 1013904223u;
    }
    out = a + (float)x;
    (void)out;
    return svcGetSystemTick() - t;
}
static void check_cpu(void) {
    osSetSpeedupEnable(false);
    svcSleepThread(20000000);
    u64 slow = spin();
    osSetSpeedupEnable(true);
    svcSleepThread(20000000);
    u64 fast = spin();
    double r = fast ? (double)slow / (double)fast : 0;
    logf_("cpu: loop %.2f ms normal, %.2f ms fast\n", ms_of(slow), ms_of(fast));
    result(r > 2.5 ? PASS : FAIL, "Speed", "fast mode is %.1fx (need 3x)", r);
}
static volatile s32 core_seen[4];
static void core_main(void *arg) { core_seen[(int)arg] = svcGetProcessorID() + 1; }
static void check_cores(void) {
    Result lim = APT_SetAppCpuTimeLimit(30);
    logf_("cores: 30%% of core 1 asked: %08lx\n", (u32)lim);
    char got[40] = "main 0";
    bool ok2 = false;
    for (int c = 1; c <= 2; c++) {
        Thread t = threadCreate(core_main, (void *)c, 8192, 0x30, c, false);
        if (t) {
            threadJoin(t, 2000000000ull);
            threadFree(t);
        }
        logf_("cores: core %d: thread %s, ran on %ld\n", c, t ? "made" : "refused", core_seen[c] - 1);
        if (core_seen[c] == c + 1) sprintf(got + strlen(got), ", extra %d", c);
        if (c == 2) ok2 = core_seen[c] == 3;
    }
    result(ok2 ? PASS : FAIL, "Cores", "%s", got);
}

/* ---- the disc image ---- */
static Handle iso;
static u64 iso_size;
static Result iso_read(u32 lsn, u32 bytes, void *out) {
    u32 got = 0;
    Result r = FSFILE_Read(iso, &got, (u64)lsn * SECTOR, out, bytes);
    return R_FAILED(r) ? r : got == bytes ? 0 : -1;
}
static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
/* a file in the image's root folder: its first sector and size */
static bool iso_find(const u8 *dir, u32 len, const char *name, u32 *lsn, u32 *size) {
    size_t nl = strlen(name);
    for (u32 i = 0; i + 34 < len;) {
        u32 n = dir[i];
        if (!n) { /* an entry never crosses a sector */
            i = (i / SECTOR + 1) * SECTOR;
            continue;
        }
        if (i + n > len) break;
        if (dir[i + 32] >= nl && i + 33 + nl <= len && !memcmp(dir + i + 33, name, nl) && (dir[i + 32] == nl || dir[i + 33 + nl] == ';')) {
            *lsn = le32(dir + i + 2);
            *size = le32(dir + i + 10);
            return true;
        }
        i += n;
    }
    return false;
}
static const struct { const char *sha, *name; } discs[] = { /* hashes only: tools/vita/discs.tsv */
    {"1993a4daa9e90205ebd00d332517c5dace3d2411ba0a3952008048b98f5a6298", "Final Mix (Japanese)"},
    {"53eca29e315f43f6cb63960f32d1737b2ea3f95e3954d6b7027f4054ca64954d", "Final Mix, English 2026-02-26"},
    {"ef2a55e961fd26f6a542a43a4bc484acee79c8c48cb55b37f30157240deef2f0", "Final Mix, English v2.001"},
};
/* what the game reads up to its title screen (first sector, sectors), from the PC version's log */
static const u32 title_reads[][2] = {{282, 1}, {2450, 26}, {68433, 15}, {68448, 26}, {25597, 1}, {165215, 129}, {35904, 106}, {25595, 2},
    {188357, 33}, {99293, 15}, {40063, 87}, {27221, 214}, {272052, 2}, {272054, 2}, {272044, 8}, {272056, 309}};

static void check_disc(void) {
    Result r = FSUSER_OpenFileDirectly(&iso, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, ISO_PATH), FS_OPEN_READ, 0);
    if (R_FAILED(r)) {
        logf_("disc: open %s: %08lx\n", ISO_PATH, (u32)r);
        result(SKIP, "Disc", "no " ISO_PATH);
        return;
    }
    u8 *buf = linearAlloc(MIB);
    if (!buf) {
        result(FAIL, "Disc", "no memory for the buffer");
        FSFILE_Close(iso);
        return;
    }
    FSFILE_GetSize(iso, &iso_size);
    logf_("disc: %llu bytes\n", iso_size);
    r = iso_read(16, SECTOR, buf);
    if (r || memcmp(buf + 1, "CD001", 5)) {
        result(FAIL, "Disc", "not a disc image (%08lx)", (u32)r);
        goto done;
    }
    u32 dl = le32(buf + 158), dn = le32(buf + 166), lsn = 0, size = 0;
    if (dn > 64 * 1024) dn = 64 * 1024;
    u8 *dir = malloc(dn);
    if (!dir || iso_read(dl, dn, buf)) {
        free(dir);
        result(FAIL, "Disc", "its folder cannot be read");
        goto done;
    }
    memcpy(dir, buf, dn);
    bool found = iso_find(dir, dn, "SLPS_251.98", &lsn, &size);
    free(dir);
    if (!found || size > 16 * MIB) {
        result(FAIL, "Disc", "not Kingdom Hearts Final Mix");
        goto done;
    }
    Sha256 h;
    sha256_init(&h);
    u64 t = svcGetSystemTick();
    for (u32 at = 0; at < size && !r; at += MIB) {
        u32 n = size - at < MIB ? size - at : MIB;
        r = iso_read(lsn + at / SECTOR, n, buf);
        if (!r) sha256_add(&h, buf, n);
    }
    char hex[65];
    sha256_hex(&h, hex);
    const char *name = NULL;
    for (size_t i = 0; i < sizeof discs / sizeof *discs; i++)
        if (!strcmp(hex, discs[i].sha)) name = discs[i].name;
    logf_("disc: SLPS_251.98 at sector %lu, %lu bytes, sha256 %s, read and checked in %.0f ms (%08lx)\n", lsn, size, hex, ms_of(svcGetSystemTick() - t), (u32)r);
    result(!r && name ? PASS : FAIL, "Disc", "%s", r ? "a read failed" : name ? name : "a version I do not know");

    /* one long read, 8 MiB in 1 MiB pieces */
    t = svcGetSystemTick();
    for (u32 i = 0; i < 8 && !r; i++) r = iso_read(4096 + i * (MIB / SECTOR), MIB, buf);
    double ms = ms_of(svcGetSystemTick() - t);
    if (r) result(FAIL, "SD speed", "a read failed (%08lx)", (u32)r);
    else result(ms < 4000 ? PASS : FAIL, "SD speed", "%.1f MB a second", 8000.0 / ms);

    /* the title screen's own reads */
    double worst = 0, sum = 0;
    size_t nr = sizeof title_reads / sizeof *title_reads, i;
    for (i = 0; i < nr; i++) {
        t = svcGetSystemTick();
        r = iso_read(title_reads[i][0], title_reads[i][1] * SECTOR, buf);
        ms = ms_of(svcGetSystemTick() - t);
        logf_("disc: title read %2u: sector %lu, %lu sectors: %.1f ms (%08lx)\n", (unsigned)i + 1, title_reads[i][0], title_reads[i][1], ms, (u32)r);
        if (r) break;
        sum += ms;
        if (ms > worst) worst = ms;
    }
    if (i < nr) result(FAIL, "Title", "read %u failed: image too short?", (unsigned)i + 1);
    else result(PASS, "Title", "16 reads in %.0f ms, slowest %.0f", sum, worst);
done:
    linearFree(buf);
    FSFILE_Close(iso);
}

/* ---- buttons ---- */
static const struct { u32 key; const char *name; } keys[] = {
    {KEY_A, "A"}, {KEY_B, "B"}, {KEY_X, "X"}, {KEY_Y, "Y"}, {KEY_L, "L"}, {KEY_R, "R"}, {KEY_ZL, "ZL"}, {KEY_ZR, "ZR"},
    {KEY_DUP, "Up"}, {KEY_DDOWN, "Down"}, {KEY_DLEFT, "Left"}, {KEY_DRIGHT, "Right"}, {KEY_START, "Start"}, {KEY_SELECT, "Select"}};
#define NKEYS (sizeof keys / sizeof *keys)
enum { S_PAD = NKEYS, S_CSTICK, S_TOUCH, NSEEN };

int main(void) {
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, &bottom);
    consoleInit(GFX_TOP, &top);
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/kh1", 0777);

    printf("\x1b[36mKH1 3DS test\x1b[0m  (no game data inside)\n\n");
    u8 model = 0xFF;
    bool is_new = false;
    if (R_SUCCEEDED(cfguInit())) {
        CFGU_GetSystemModel(&model);
        cfguExit();
    }
    APT_CheckNew3DS(&is_new);
    static const char *const models[] = {"3DS", "3DS XL", "New 3DS", "2DS", "New 3DS XL", "New 2DS XL"};
    logf_("KH1 3DS test, built " __DATE__ "\nmodel %u, new %d, system version %08lx, kernel %08lx\n", model, is_new, osGetFirmVersion(), osGetKernelVersion());
    result(is_new ? PASS : FAIL, "Console", "%s", model < 6 ? models[model] : "unknown");
    bool enough = check_memory();
    check_cpu();
    check_cores();
    check_disc();
    logf_("result: %d passed, %d failed, %d skipped\n", n_pass, n_fail, n_skip);
    printf("\n%s%d passed, %d failed, %d skipped\x1b[0m\n", n_fail ? "\x1b[31m" : "\x1b[32m", n_pass, n_fail, n_skip);
    if (!enough) printf("\nToo little memory. Power the console off,\nthen open this from the HOME Menu first.\n");
    bool saved = log_save();
    printf("\n%s\n", saved ? "Log: SD:/3ds/kh1/test-log.txt" : "\x1b[31mThe log could not be saved\x1b[0m");
    printf("Now press every button, move both sticks\nand touch the lower screen.\nSTART + SELECT together: exit\n");

    bool seen[NSEEN] = {false}, all_logged = false;
    while (aptMainLoop()) {
        gspWaitForVBlank();
        hidScanInput();
        u32 held = hidKeysHeld();
        circlePosition pad, cs;
        touchPosition tp;
        hidCircleRead(&pad);
        hidCstickRead(&cs);
        hidTouchRead(&tp);
        if (abs(pad.dx) > 100 || abs(pad.dy) > 100) seen[S_PAD] = true;
        if (abs(cs.dx) > 60 || abs(cs.dy) > 60) seen[S_CSTICK] = true;
        if (held & KEY_TOUCH) seen[S_TOUCH] = true;
        consoleSelect(&bottom);
        printf("\x1b[1;1HButtons (green = seen)\n\n");
        int left = 0;
        for (size_t i = 0; i < NKEYS; i++) {
            if (held & keys[i].key) seen[i] = true;
            printf(" %s%-7s\x1b[0m%s", held & keys[i].key ? "\x1b[30;42m" : seen[i] ? "\x1b[32m" : "\x1b[37m", keys[i].name, i % 4 == 3 ? "\n\n" : "");
        }
        printf("\n\n %sCircle Pad\x1b[0m %4d %4d   \n", seen[S_PAD] ? "\x1b[32m" : "", pad.dx, pad.dy);
        printf(" %sC-Stick\x1b[0m    %4d %4d   \n", seen[S_CSTICK] ? "\x1b[32m" : "", cs.dx, cs.dy);
        printf(" %sTouch\x1b[0m      %4d %4d   \n", seen[S_TOUCH] ? "\x1b[32m" : "", tp.px, tp.py);
        for (size_t i = 0; i < NSEEN; i++) left += !seen[i];
        if (left) printf("\n %d left to try        ", left);
        else printf("\n \x1b[32mEvery control works\x1b[0m   ");
        consoleSelect(&top);
        if (!left && !all_logged) {
            all_logged = true;
            logf_("controls: all %d seen\n", NSEEN);
            log_save();
        }
        gfxFlushBuffers();
        gfxSwapBuffers();
        if ((held & (KEY_START | KEY_SELECT)) == (KEY_START | KEY_SELECT)) break;
    }
    if (!all_logged) {
        logf_("controls not seen:");
        for (size_t i = 0; i < NSEEN; i++)
            if (!seen[i]) logf_(" %s", i < NKEYS ? keys[i].name : i == S_PAD ? "CirclePad" : i == S_CSTICK ? "CStick" : "Touch");
        logf_("\n");
    }
    logf_("closed normally\n");
    log_save();
    gfxExit();
    return 0;
}
