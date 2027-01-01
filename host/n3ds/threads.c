/* pthread_create on the New 3DS's third core (the link's --wrap): the port makes a thread only for the graphics side of a
 * frame (host/null/gsqueue.c, KH1_HOST_GPUQ=1 with KH1_HOST_GSWORKER=0: the GS packets, the recorder and render.c), which
 * then runs beside the game.  libctru's own puts every thread on the core of its maker. */
#include <3ds.h>
#include <pthread.h>
#include <stdio.h>
#include "n3ds.h"

#define STACK (256 * 1024)
int kh1_n3ds_threads;

/* The game's own threads end before the app does (main.c kh1_n3ds_quit): each looks at kh1_n3ds_closing where it waits, and is waited for */
volatile bool kh1_n3ds_closing;
static Thread own[16];
static int nown;
Thread kh1_n3ds_thread(ThreadFunc fn, void *arg, size_t stack, int prio, int core) {
    Thread h = threadCreate(fn, arg, stack, prio, core, false);
    if (h && nown < 16) own[nown++] = h;
    return h;
}
/* core 1 is the system's too: a thread of ours is only let there once the app has asked for a share of its time (the emulator lets it at
 * once: the log's thread, made before the drawing's asked, never ran on a console) */
u32 kh1_n3ds_core1(void) {
    static u32 percent;
    Result r = 0;
    if (percent) return percent;
    for (percent = 80; R_FAILED(r = APT_SetAppCpuTimeLimit(percent)) && percent > 20; percent -= 10) ;
    printf("kh1-n3ds: core 1: %lu %% of it (%08lx)\n", percent, r);
    return percent;
}
/* where a thread of ours waits: does not come back when the app closes */
void kh1_n3ds_ends(void) { if (kh1_n3ds_closing && threadGetCurrent()) threadExit(0); }
int kh1_n3ds_threads_end(void) { /* how many did not end in time */
    int i, left = 0;
    extern void kh1_gpuq_wake(void);
    kh1_n3ds_closing = true;
    __dmb();
    if (kh1_n3ds_threads) kh1_gpuq_wake();
    for (i = 0; i < nown; i++) if (R_FAILED(threadJoin(own[i], 1500000000ull))) left++;
    return left;
}

int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *arg) {
    s32 prio = 0x30;
    Thread h;
    int core = 2;
    (void)a;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    h = kh1_n3ds_thread((ThreadFunc)(void *)fn, arg, STACK, prio, core);
    if (!h) h = kh1_n3ds_thread((ThreadFunc)(void *)fn, arg, STACK, prio, core = -2);
    printf("kh1-n3ds: thread %d on core %d: %s\n", kh1_n3ds_threads + 1, core, h ? "runs" : "REFUSED");
    if (!h) return 11; /* EAGAIN */
    kh1_n3ds_threads++;
    *t = (pthread_t)(uintptr_t)h;
    return 0;
}
