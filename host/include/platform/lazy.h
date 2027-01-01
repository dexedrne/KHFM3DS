#ifndef PLATFORM_LAZY_H
#define PLATFORM_LAZY_H
/* Large tables that most runs never touch (a check's second copy, a feature that is off): on the New 3DS, whose .bss is real
 * memory from the first instruction on, each is taken from the heap, zeroed, when it is first named.  Elsewhere they stay arrays.
 *
 *     #ifdef KH1_N3DS
 *     static void *tab_lz;
 *     #define tab (*(Entry (*)[N])kh1_lazy(&tab_lz, sizeof(Entry[N])))
 *     #else
 *     static Entry tab[N];
 *     #endif
 *
 * &tab[i], sizeof tab and tab = 0 to start with all hold.  One thread at a time may be the first to name a table. */
#ifdef KH1_N3DS
void *kh1_lazy_take(void **p, unsigned long n); /* host/n3ds/main.c */
static __inline__ __attribute__((unused)) void *kh1_lazy(void **p, unsigned long n) { return __builtin_expect(*p != 0, 1) ? *p : kh1_lazy_take(p, n); }
#endif
#endif
