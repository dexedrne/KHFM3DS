/* KH1_N3DS_MTXTEST=1, a test: fast.S's products against the plain ones, bit for bit, on numbers of every size and with the result written over what it is made of */
extern void sceVu0MulMatrix(float (*)[4], float (*)[4], float (*)[4]), sceVu0ApplyMatrix(float *, float (*)[4], float *), sceVu0CopyMatrix(float (*)[4], float (*)[4]), kh1_mtx_apply1(float *, float (*)[4], const float *);
static u32 mt_seed = 1234567;
static u32 mt_rnd(void) { mt_seed ^= mt_seed << 13; mt_seed ^= mt_seed >> 17; mt_seed ^= mt_seed << 5; return mt_seed; }
static float mt_num(void) {
    const u32 r = mt_rnd(), k = r & 31;
    union { u32 u; float f; } v;
    if (k < 5) return k == 0 ? -0.0f : k == 1 ? 1.0f : k == 2 ? -1.0f : 0.0f;
    if (k == 5) { v.u = (mt_rnd() & 0x807FFFFFu) | (1u + mt_rnd() % 253u) << 23; return v.f; } /* any size */
    return (float)(s32)mt_rnd() * (k & 1 ? 4.6566e-10f : 4.6566e-7f);
}
static __attribute__((noinline)) void mt_apply(float *d, float (*m)[4], const float *v) {
    float r[4]; int j;
    for (j = 0; j < 4; j++) { volatile float a = m[0][j] * v[0], b = m[1][j] * v[1], c = m[2][j] * v[2], e = m[3][j] * v[3]; volatile float t = a + b; t = t + c; t = t + e; r[j] = t; }
    memcpy(d, r, 16);
}
static void mtx_test(void) {
    float a[4][4], b[4][4], c[4][4], d[4][4], v[4];
    unsigned n, i, bad[4] = { 0 };
    u64 t0, t1;
    for (n = 0; n < 20000; n++) {
        for (i = 0; i < 16; i++) { a[i >> 2][i & 3] = mt_num(); b[i >> 2][i & 3] = mt_num(); }
        for (i = 0; i < 4; i++) mt_apply(c[i], a, b[i]);
        memcpy(d, n % 3 == 1 ? a : b, 64);
        if (n % 3 == 0) sceVu0MulMatrix(d, a, b); else if (n % 3 == 1) sceVu0MulMatrix(d, d, b); else sceVu0MulMatrix(d, a, d);
        bad[0] += memcmp(c, d, 64) != 0;
        memcpy(v, b[0], 16); mt_apply(c[0], a, v);
        if (n & 1) sceVu0ApplyMatrix(v, a, v); else { memcpy(d[1], v, 16); sceVu0ApplyMatrix(v, a, d[1]); }
        bad[1] += memcmp(c[0], v, 16) != 0;
        memcpy(v, b[1], 16); v[3] = 1.0f; mt_apply(c[0], a, v); v[3] = 77.0f; kh1_mtx_apply1(v, a, v);
        bad[2] += memcmp(c[0], v, 16) != 0;
        sceVu0CopyMatrix(d, b); bad[3] += memcmp(d, b, 64) != 0;
    }
    t0 = svcGetSystemTick(); for (n = 0; n < 20000; n++) sceVu0MulMatrix(d, a, b); t1 = svcGetSystemTick();
    printf("kh1-mtx: 20000 of each against the plain form: products %u differ, points %u, places %u, copies %u; a product %u ns\n", bad[0], bad[1], bad[2], bad[3], (unsigned)((t1 - t0) * 1000000000ull / SYSCLOCK_ARM11 / 20000));
}
