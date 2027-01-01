/* The sums of timing.S's test build: a line every 60 vblanks (main.c), inclusive times. */
#ifdef KH1_N3DS_TIMING
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#define N 11
static const char *const name[N] = { "drawing lists walked", "effects", "waterfall model", "game step", "(of it) effects task", "motion", "skeleton",
                                     "characters' lists", "graphics: the frame", "wait for graphics", "vblank and pace" };
static u64 t0[N], sum[N];
static unsigned depth[N], calls[N], ret[N][8];
unsigned kh1_time_in(int id, unsigned lr) {
    if (depth[id] < 8) ret[id][depth[id]] = lr;
    if (!depth[id]++) t0[id] = svcGetSystemTick();
    calls[id]++;
    return 0;
}
unsigned kh1_time_out(int id) {
    if (!--depth[id]) sum[id] += svcGetSystemTick() - t0[id];
    return ret[id][depth[id]];
}
void kh1_time_report(unsigned pictures) {
    printf("kh1-n3ds: times, ms a picture:");
    for (int i = 0; i < N; i++) {
        printf(" %s %.2f (%u);", name[i], (double)sum[i] * 1000 / SYSCLOCK_ARM11 / pictures, calls[i] / pictures);
        sum[i] = calls[i] = 0;
    }
    printf("\n");
}
#endif
