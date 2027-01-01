/* The order of a shape's triangles, for a chip that remembers the last FIFO corners it has worked out (the New 3DS's: about 16 of a draw, by their number).
 * Each time the triangle with the most corners still remembered, of those that touch one; where none does, the first left.  Kept only when it names fewer
 * corners anew than the order given: never worse.  A triangle's own three stay in their order (its facing).  Opaque shapes only: the picture's depths decide */
#pragma once
#define NAT_FIFO 16
static u32 nat_order_cost(const u16 *ix, u32 ni) {
    u16 q[NAT_FIFO];
    u32 i, k, n = 0, at = 0;
    for (k = 0; k < NAT_FIFO; k++) q[k] = 0xFFFF;
    for (i = 0; i < ni; i++) {
        for (k = 0; k < NAT_FIFO && q[k] != ix[i]; k++) {}
        if (k == NAT_FIFO) { q[at++ % NAT_FIFO] = ix[i]; n++; }
    }
    return n;
}
/* w: the caller's room, nv * 2 + 2 + ni * 2 + ni / 3 words of 16 bits (the corners' lists, the new order, what is done).  1: ix is in a new order */
static int nat_order(u16 *ix, u32 ni, u32 nv, u16 *w) {
    const u32 nt = ni / 3;
    u16 *const first = w, *const left = w + nv + 1, *const list = left + nv + 1, *const out = list + ni, *const done = out + ni, q[NAT_FIFO];
    u32 i, k, t, n = 0, at = 0, next = 0;
    if (nt < 3 || ni % 3 || nt > 0xFFFE || ni > 0xFFFE) return 0;
    for (i = 0; i <= nv; i++) first[i] = left[i] = 0;
    for (i = 0; i < ni; i++) first[ix[i] + 1]++;
    for (i = 0; i < nv; i++) first[i + 1] = (u16)(first[i + 1] + first[i]);
    for (i = 0; i < ni; i++) { const u32 v = ix[i]; list[first[v] + left[v]++] = (u16)(i / 3); }
    for (t = 0; t < nt; t++) done[t] = 0;
    for (k = 0; k < NAT_FIFO; k++) q[k] = 0xFFFF;
    while (n < nt) {
        u32 best = 0xFFFF, most = 0, few = ~0u;
        for (k = 1; k <= NAT_FIFO; k++) { /* the latest first */
            const u16 v = q[(at - k) % NAT_FIFO];
            if (v == 0xFFFF) continue;
            for (i = first[v]; i < first[v + 1]; i++) {
                const u16 *c;
                u32 j, m, in = 0, l = 0;
                if (done[t = list[i]]) continue;
                c = ix + t * 3;
                for (m = 0; m < 3; m++) { for (j = 0; j < NAT_FIFO && q[j] != c[m]; j++) {} in += j < NAT_FIFO; l += left[c[m]]; }
                if (in > most || (in == most && l < few)) { best = t; most = in; few = l; } /* (of as many, the one whose corners have the fewest triangles left: no loose ends) */
            }
        }
        if (best == 0xFFFF) { while (done[next]) next++; best = next; }
        done[best] = 1;
        for (k = 0; k < 3; k++) {
            const u16 v = ix[best * 3 + k];
            u32 j;
            out[n * 3 + k] = v;
            left[v]--;
            for (j = 0; j < NAT_FIFO && q[j] != v; j++) {}
            if (j == NAT_FIFO) q[at++ % NAT_FIFO] = v;
        }
        n++;
    }
    if (nat_order_cost(out, ni) >= nat_order_cost(ix, ni)) return 0;
    for (i = 0; i < ni; i++) ix[i] = out[i];
    return 1;
}
