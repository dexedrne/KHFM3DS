/* host/n3ds/fast.S against plain loops: every pair of alignments, sizes 0 to 200 and some large, the bytes around untouched.
 *   arm-linux-gnueabi-gcc -marm -march=armv6k -static -O1 -fno-builtin -DMINE tools/n3ds/fast_test.c host/n3ds/fast.S (names prefixed: see below) */
#include <stdio.h>
#include <stdlib.h>
#define M 6000
void *t_memcpy(void *, const void *, unsigned); int t_memcmp(const void *, const void *, unsigned); void *t_memset(void *, int, unsigned);
static unsigned char a[M + 64] __attribute__((aligned(32))), b[M + 64] __attribute__((aligned(32))), c[M + 64] __attribute__((aligned(32)));
static int sgn(int x) { return x < 0 ? -1 : x > 0; }
static int slow(const unsigned char *p, const unsigned char *q, unsigned n) { for (unsigned i = 0; i < n; i++) if (p[i] != q[i]) return p[i] - q[i]; return 0; }
int main(void) {
    unsigned bad = 0, tests = 0, n, i, x, y;
    srand(1);
    for (x = 0; x < 8; x++) for (y = 0; y < 8; y++) for (n = 0; n < 330; n++) {
        unsigned len = n < 260 ? n : 260 + (unsigned)rand() % (M - 300);
        for (i = 0; i < M + 64; i++) { a[i] = (unsigned char)rand(); b[i] = c[i] = (unsigned char)rand(); }
        if (t_memcpy(b + 16 + x, a + 16 + y, len) != b + 16 + x) bad++;
        for (i = 0; i < len; i++) c[16 + x + i] = a[16 + y + i];
        for (i = 0; i < M + 64; i++) if (b[i] != c[i]) { bad++; printf("memcpy %u %u %u at %d\n", x, y, len, (int)i - 16 - (int)x); break; }
        if (t_memcmp(b + 16 + x, a + 16 + y, len)) { bad++; printf("memcmp equal %u %u %u\n", x, y, len); }
        for (i = 0; i < 4 && len; i++) { /* one byte or two changed */
            unsigned at = (unsigned)rand() % len, at2 = (unsigned)rand() % len;
            unsigned char was = b[16 + x + at], was2;
            b[16 + x + at] ^= (unsigned char)(1 + rand() % 255);
            was2 = b[16 + x + at2];
            if (i & 1) b[16 + x + at2] ^= (unsigned char)(1 + rand() % 255);
            if (sgn(t_memcmp(b + 16 + x, a + 16 + y, len)) != sgn(slow(b + 16 + x, a + 16 + y, len))) { bad++; printf("memcmp %u %u %u at %u\n", x, y, len, at); }
            b[16 + x + at2] = was2; b[16 + x + at] = was;
            tests++;
        }
        if (t_memset(b + 16 + x, (int)(n * 37 + y) - 90, len) != b + 16 + x) bad++;
        for (i = 0; i < len; i++) c[16 + x + i] = (unsigned char)((int)(n * 37 + y) - 90);
        for (i = 0; i < M + 64; i++) if (b[i] != c[i]) { bad++; printf("memset %u %u at %d\n", x, len, (int)i - 16 - (int)x); break; }
        tests += 3;
        if (bad > 10) return 1;
    }
    printf("%u tests, %u wrong\n", tests, bad);
    return bad != 0;
}
