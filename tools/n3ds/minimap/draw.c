/* draw IN OUT: one room's floor as the owner's minimaps, as clean as Kingdom Hearts II's: a smooth outline, thin lines where the floor steps, a straight red bar
 * from wall to wall in each doorway, and what lies behind it fading away.  IN (text): "scale ox oy", then "f n y x z ..." a piece of floor in panel pixels
 * and its height, "d x0 y0 x1 y1" a door.  OUT: 320 x 147 RGB565, the rows between the header and the bar.  Worked out S times as fine, then averaged */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { S = 6, W = 320 * S, H = 147 * S, N = W * H };
static float ht[N]; static unsigned char m[N], t[N], beyond[N]; static float d2[N], out[N * 3]; static int who[N], st[N], lab[N];
static float doors[64][4]; static int nd, pad[64]; /* pad: a square on the floor, not a sheet across a doorway; its two corners */
/* squared distance to the nearest pixel where f is set (Felzenszwalb), and which that is */
static void edt(const unsigned char *f, int want) {
    static float g[W > H ? W : H], z[(W > H ? W : H) + 1]; static int v[W > H ? W : H], gi[W > H ? W : H];
    for (int y = 0; y < H; y++) { int l = -1000000; for (int x = 0; x < W; x++) { if (f[y * W + x] == want) l = x; who[y * W + x] = l; } l = 1000000; for (int x = W - 1; x >= 0; x--) { if (f[y * W + x] == want) l = x; if (l - x < x - who[y * W + x]) who[y * W + x] = l; } }
    for (int x = 0; x < W; x++) {
        int k = -1;
        for (int y = 0; y < H; y++) { int a = who[y * W + x]; gi[y] = a; g[y] = a < 0 || a >= W ? 1e12f : (float)(a - x) * (a - x); }
        for (int q = 0; q < H; q++) { if (g[q] >= 1e12f) continue; float s = -1e20f; while (k >= 0) { s = ((g[q] + (float)q * q) - (g[v[k]] + (float)v[k] * v[k])) / (2.f * q - 2.f * v[k]); if (s <= z[k]) k--; else break; } if (k < 0) s = -1e20f; v[++k] = q; z[k] = s; z[k + 1] = 1e20f; }
        if (k < 0) { for (int y = 0; y < H; y++) d2[y * W + x] = 1e12f, who[y * W + x] = -1; continue; }
        int n = k; k = 0;
        static int res[W > H ? W : H];
        for (int q = 0; q < H; q++) { while (k < n && z[k + 1] < q) k++; d2[q * W + x] = (float)(q - v[k]) * (q - v[k]) + g[v[k]]; res[q] = v[k] * W + gi[v[k]]; }
        for (int q = 0; q < H; q++) who[q * W + x] = res[q];
    }
}
static void grow(float r) { edt(m, 1); for (int i = 0; i < N; i++) m[i] = d2[i] <= r * r; }
static void shrink(float r) { edt(m, 0); for (int i = 0; i < N; i++) m[i] = d2[i] > r * r; }
static void blur(float *a, int r) { /* three boxes */
    static float b[N];
    for (int p = 0; p < 3; p++) {
        for (int y = 0; y < H; y++) { double s = 0; for (int x = -r; x < W; x++) { if (x + r < W) s += a[y * W + x + r]; if (x - r - 1 >= 0) s -= a[y * W + x - r - 1]; if (x >= 0) b[y * W + x] = (float)(s / (2 * r + 1)); } }
        for (int x = 0; x < W; x++) { double s = 0; for (int y = -r; y < H; y++) { if (y + r < H) s += b[(y + r) * W + x]; if (y - r - 1 >= 0) s -= b[(y - r - 1) * W + x]; if (y >= 0) a[y * W + x] = (float)(s / (2 * r + 1)); } }
    }
}
static int flood(const unsigned char *f, int from, int id) { int n = 0, c = 0; st[n++] = from; lab[from] = id; while (n) { int i = st[--n], x = i % W, y = i / W; c++; const int q[4] = { x ? i - 1 : -1, x < W - 1 ? i + 1 : -1, y ? i - W : -1, y < H - 1 ? i + W : -1 }; for (int k = 0; k < 4; k++) if (q[k] >= 0 && f[q[k]] && !lab[q[k]]) { lab[q[k]] = id; st[n++] = q[k]; } } return c; }
static float bar(int k, float x, float y, float half, float *along) { /* how far outside of door k's bar (0: in it), in fine pixels */
    const float *d = doors[k]; float ux = d[2] - d[0], uy = d[3] - d[1], l = hypotf(ux, uy), a, b; if (l < 1e-3f) return 1e9f; ux /= l; uy /= l;
    a = (x - d[0]) * ux + (y - d[1]) * uy; b = fabsf((x - d[0]) * uy - (y - d[1]) * ux); if (along) *along = a / l;
    a = a < 0 ? -a : a > l ? a - l : 0; b = b > half ? b - half : 0; return hypotf(a, b);
}
/* a door's bar from wall to wall: moved onto the floor if it stands just outside, then as long as the floor is wide there (not much past the door's own ends) */
static int on(float x, float y) { const int a = (int)floorf(x), b = (int)floorf(y); return a >= 0 && b >= 0 && a < W && b < H && m[b * W + a]; }
static void padded(float *d) { /* a square: the bar goes along the side where the floor ends; between two walls, across; in the open, level through its middle */
    float x0 = fminf(d[0], d[2]), x1 = fmaxf(d[0], d[2]), y0 = fminf(d[1], d[3]), y1 = fmaxf(d[1], d[3]), out[4] = { 0, 0, 0, 0 }; const float q = 2.f * S, cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    for (int i = 0; i < 40; i++) { const float t = (i + .5f) / 40, x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t; out[0] += !on(x0 - q, y); out[1] += !on(x1 + q, y); out[2] += !on(x, y0 - q); out[3] += !on(x, y1 + q); }
    const int l = out[0] > 24, r = out[1] > 24, t = out[2] > 24, b = out[3] > 24;
    if (l && r && !(t && b)) { d[0] = x0; d[2] = x1; d[1] = d[3] = t ? y0 : b ? y1 : cy; }
    else if (t && b && !(l && r)) { d[1] = y0; d[3] = y1; d[0] = d[2] = l ? x0 : r ? x1 : cx; }
    else if (t || b) { d[0] = x0; d[2] = x1; d[1] = d[3] = t ? y0 : y1; }
    else if (l || r) { d[1] = y0; d[3] = y1; d[0] = d[2] = l ? x0 : x1; }
    else { d[0] = x0; d[2] = x1; d[1] = d[3] = cy; }
}
static int fitted(float *d) { /* 0: no floor near it, or as wide as a field: no doorway */
    float ux = d[2] - d[0], uy = d[3] - d[1], l = hypotf(ux, uy), cx = (d[0] + d[2]) / 2, cy = (d[1] + d[3]) / 2; if (l < 1) return 0; ux /= l; uy /= l;
    for (int o = 0; o <= 9 * S; o++) for (int side = -1; side <= 1; side += 2) {
        const float nx = cx - uy * o * side, ny = cy + ux * o * side; float at = 0, best = 1e9f, a, b; const float more = 5.f * S;
        for (float k = -l / 2; k <= l / 2; k += 1) if (on(nx + ux * k, ny + uy * k) && fabsf(k) < best) best = fabsf(k), at = k;
        if (best > 1e8f) continue;
        for (a = at; on(nx + ux * a, ny + uy * a) && a > -l / 2 - more; a -= 1) ;
        for (b = at; on(nx + ux * b, ny + uy * b) && b < l / 2 + more; b += 1) ;
        if (a <= -l / 2 - more) a = -l / 2; 
        if (b >= l / 2 + more) b = l / 2;
        if (b - a < 2.5f * S && o < 9 * S) continue; /* (grazes a corner: further in) */
        a -= 1.f * S; b += 1.f * S;
        if (b - a < 7.f * S) { const float q = (a + b) / 2; a = q - 3.5f * S; b = q + 3.5f * S; }
        if (b - a > 62.f * S) return 0;
        d[0] = nx + ux * a; d[1] = ny + uy * a; d[2] = nx + ux * b; d[3] = ny + uy * b; return 1;
    }
    return 0;
}
int main(int c, char **v) {
    static char line[4096]; FILE *f = c > 2 ? fopen(v[1], "r") : NULL; float lo = 1e30f, hi = -1e30f; if (!f) return 1;
    for (int i = 0; i < N; i++) ht[i] = 1e30f;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'p') { float *d = doors[nd]; if (nd < 64 && sscanf(line + 1, "%f %f %f %f", d, d + 1, d + 2, d + 3) == 4) { for (int i = 0; i < 4; i++) d[i] *= S; pad[nd++] = 1; } }
        else if (line[0] == 'd') { float *d = doors[nd]; if (nd < 64 && sscanf(line + 1, "%f %f %f %f", d, d + 1, d + 2, d + 3) == 4) { for (int i = 0; i < 4; i++) d[i] *= S; nd++; } }
        else if (line[0] == 'f') { /* a piece of floor: the highest seen from above stays (heights grow downwards) */
            float p[4][3]; int n, o, k = 0; char *q = line + 1; if (sscanf(q, "%d%n", &n, &o) != 1 || n < 3 || n > 4) continue; q += o;
            for (; k < n; k++) { if (sscanf(q, "%f %f %f%n", &p[k][0], &p[k][1], &p[k][2], &o) != 3) break; q += o; p[k][0] *= S; p[k][1] *= S; }
            if (k < n) continue;
            for (int tr = 0; tr + 2 < n; tr++) {
                const float *a = p[0], *b = p[tr + 1], *e = p[tr + 2]; float ar = (b[0] - a[0]) * (e[1] - a[1]) - (b[1] - a[1]) * (e[0] - a[0]); if (fabsf(ar) < 1e-6f) continue;
                int x0 = (int)floorf(fminf(a[0], fminf(b[0], e[0]))), x1 = (int)ceilf(fmaxf(a[0], fmaxf(b[0], e[0]))), y0 = (int)floorf(fminf(a[1], fminf(b[1], e[1]))), y1 = (int)ceilf(fmaxf(a[1], fmaxf(b[1], e[1])));
                if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= W) x1 = W - 1; if (y1 >= H) y1 = H - 1;
                for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
                    float X = x + .5f, Y = y + .5f, w0 = ((b[0] - X) * (e[1] - Y) - (b[1] - Y) * (e[0] - X)) / ar, w1 = ((e[0] - X) * (a[1] - Y) - (e[1] - Y) * (a[0] - X)) / ar, w2 = 1 - w0 - w1;
                    if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
                    float h = w0 * a[2] + w1 * b[2] + w2 * e[2]; if (h < ht[y * W + x]) ht[y * W + x] = h; m[y * W + x] = 1;
                }
            }
        }
    }
    fclose(f);
    memcpy(t, m, N); int had = 0, left = 0; for (int i = 0; i < N; i++) had += t[i];
    grow(1.1f * S); shrink(1.1f * S); /* cracks and slits */
    { static float a[N]; for (int i = 0; i < N; i++) a[i] = m[i]; blur(a, S / 2); for (int i = 0; i < N; i++) m[i] = a[i] > .5f; } /* no teeth */
    shrink(.55f * S); grow(.55f * S); /* hairs */
    { /* specks */ memset(lab, 0, sizeof lab); int id = 0; static int size[100000]; for (int i = 0; i < N; i++) if (m[i] && !lab[i] && id < 99998) { id++; size[id] = flood(m, i, id); } for (int i = 0; i < N; i++) if (m[i] && size[lab[i]] < 14 * S * S) m[i] = 0;
      for (int i = 0; i < N; i++) t[i] &= m[i]; }
    for (int i = 0; i < N; i++) left += t[i];
    if (left * 10 < had * 7) { /* a path so long and thin that it went with the hairs: all of it, made wide enough to be seen */ for (int i = 0; i < N; i++) t[i] = ht[i] < 1e29f; memcpy(m, t, N); grow(1.3f * S); shrink(.4f * S); }
    { /* small holes */ static unsigned char inv[N]; for (int i = 0; i < N; i++) inv[i] = !m[i]; memset(lab, 0, sizeof lab); int id = 0; static int size[100000]; for (int i = 0; i < N; i++) if (inv[i] && !lab[i] && id < 99998) { id++; size[id] = flood(inv, i, id); } for (int i = 0; i < N; i++) if (inv[i] && size[lab[i]] < 10 * S * S) m[i] = 1; }
    { int n = 0; for (int k = 0; k < nd; k++) { if (pad[k]) padded(doors[k]); if (fitted(doors[k])) memmove(doors[n++], doors[k], sizeof *doors); } nd = n; }
    /* heights everywhere on it, from the nearest that is known */
    edt(t, 1); { static float a[N]; for (int i = 0; i < N; i++) a[i] = who[i] >= 0 ? ht[who[i]] : 0; memcpy(ht, a, sizeof a); }
    { static float s[N]; int n = 0; for (int i = 0; i < N; i += 7) if (m[i]) s[n++] = ht[i]; int cmp(const void *, const void *); qsort(s, (size_t)n, 4, cmp); if (n) { lo = s[n * 4 / 100]; hi = s[n * 96 / 100]; } }
    /* steps: where the top surface jumps; short ones are clutter */
    static unsigned char step[N]; float jump = fmaxf(45.f, (hi - lo) * .05f);
    for (int y = 0; y < H - 1; y++) for (int x = 0; x < W - 1; x++) { int i = y * W + x; if (m[i] && ((m[i + 1] && fabsf(ht[i] - ht[i + 1]) > jump) || (m[i + W] && fabsf(ht[i] - ht[i + W]) > jump))) step[i] = 1; }
    { static unsigned char g[N], keep[N]; memcpy(keep, m, N); memcpy(m, step, N); grow(.45f * S); memcpy(g, m, N); memcpy(m, keep, N); memset(lab, 0, sizeof lab); int id = 0; static int size[100000]; for (int i = 0; i < N; i++) if (g[i] && !lab[i] && id < 99998) { id++; size[id] = flood(g, i, id); } for (int i = 0; i < N; i++) step[i] = g[i] && size[lab[i]] >= 11 * S * S; }
    static float line_[N]; for (int i = 0; i < N; i++) line_[i] = step[i]; 
    static float shade[N]; for (int i = 0; i < N; i++) { float k = hi - lo > 1 ? (hi - ht[i]) / (hi - lo) : .4f; k = k < 0 ? 0 : k > 1 ? 1 : k; shade[i] = floorf(k * 3.999f) / 3.f; } /* (four tones, the higher the lighter) */
    { /* tones of a few pixels are clutter as well: smoothed, and in four again */ static float w[N]; for (int i = 0; i < N; i++) { w[i] = m[i]; shade[i] *= m[i]; } blur(shade, S); blur(w, S); for (int i = 0; i < N; i++) shade[i] = w[i] > .01f ? shade[i] / w[i] : 0; }
    /* behind the doors: what a bar cuts off from the rest */
    { static unsigned char cut[N]; memcpy(cut, m, N); for (int k = 0; k < nd; k++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (cut[y * W + x]) { float al, q = bar(k, x + .5f, y + .5f, 0, &al); const float *d = doors[k]; const float l = hypotf(d[2] - d[0], d[3] - d[1]), past = al < 0 ? -al * l : al > 1 ? (al - 1) * l : 0; if (past < 4.f * S && q * q - past * past < 1.96f * S * S) cut[y * W + x] = 0; } /* (as if it were a little longer: a passage somewhat wider than its door) */
      memset(lab, 0, sizeof lab); int id = 0; static int size[100000]; static int whole[N]; for (int i = 0; i < N; i++) if (m[i] && !lab[i] && id < 99998) { id++; size[id] = flood(m, i, id); } memcpy(whole, lab, sizeof lab); static int big[100000]; memcpy(big, size, sizeof big);
      memset(lab, 0, sizeof lab); id = 0; for (int i = 0; i < N; i++) if (cut[i] && !lab[i] && id < 99998) { id++; size[id] = flood(cut, i, id); }
      static int best[100000], bestn[100000]; for (int i = 0; i < N; i++) if (cut[i] && size[lab[i]] > bestn[whole[i]]) { bestn[whole[i]] = size[lab[i]]; best[whole[i]] = lab[i]; }
      for (int i = 0; i < N; i++) beyond[i] = cut[i] && lab[i] != best[whole[i]] && size[lab[i]] * 4 < bestn[whole[i]];
      /* (a hall between two doors is a place to be, not what lies behind one) */
      static int bars[100000], last[100000]; memset(bars, 0, sizeof bars); for (int k = 0; k < nd; k++) for (int i = 0; i < N; i++) if (cut[i] && last[lab[i]] != k + 1 && bar(k, i % W + .5f, i / W + .5f, 1.2f * S, NULL) < 1.f * S) { last[lab[i]] = k + 1; bars[lab[i]]++; }
      for (int i = 0; i < N; i++) if (beyond[i] && bars[lab[i]] != 1) beyond[i] = 0; }
    { /* where it all lies, for the caller to fit it better */ int x0 = W, y0 = H, x1 = 0, y1 = 0; for (int i = 0; i < N; i++) if (m[i] && !beyond[i]) { int x = i % W, y = i / W; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; } printf("%.3f %.3f %.3f %.3f %d\n", (float)x0 / S, (float)y0 / S, (float)(x1 + 1) / S, (float)(y1 + 1) / S, nd); if (c > 3 && !strcmp(v[3], "look")) return 0; }
    edt(m, 0);
    const float dark[3] = { 8, 16, 24 }, low[3] = { 35, 57, 97 }, high[3] = { 74, 104, 146 }, rim[3] = { 198, 219, 239 }, red[3] = { 214, 42, 50 };
    for (int z = 1; z <= 2; z++) { /* the whole room; and for the near view twice as fine, its lines thinner for that */
    const float edge = z == 1 ? 1.25f : .8f, thick = z == 1 ? 1.75f : 1.4f; const int s_ = S / z; if (z == 2 && (c < 4 || !strcmp(v[3], "look"))) break;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const int i = y * W + x; float *o = out + 3 * i, a = 1; const float e = sqrtf(d2[i]) / S;
        for (int k = 0; k < 3; k++) o[k] = dark[k];
        if (m[i]) {
            if (beyond[i]) { float b = 1e9f; for (int k = 0; k < nd; k++) { float q = bar(k, x + .5f, y + .5f, 0, NULL); if (q < b) b = q; } a = 1 - b / (11.f * S); a = a < 0 ? 0 : a * .8f; }
            for (int k = 0; k < 3; k++) { float q = low[k] + (high[k] - low[k]) * shade[i]; if (line_[i]) q += (rim[k] - q) * .34f; if (e < edge) q = rim[k]; o[k] += (q - dark[k]) * a; }
        }
        for (int k = 0; k < nd; k++) if (bar(k, x + .5f, y + .5f, thick * S, NULL) <= 0) for (int j = 0; j < 3; j++) o[j] = red[j];
    }
    if (!(f = fopen(v[z + 1], "wb"))) return 1;
    for (int y = 0; y < 147 * z; y++) for (int x = 0; x < 320 * z; x++) { float s[3] = { 0, 0, 0 }; for (int j = 0; j < s_; j++) for (int i = 0; i < s_; i++) for (int k = 0; k < 3; k++) s[k] += out[((y * s_ + j) * W + x * s_ + i) * 3 + k]; unsigned r = (unsigned)(s[0] / (s_ * s_) * 31 / 255 + .5f), g = (unsigned)(s[1] / (s_ * s_) * 63 / 255 + .5f), b = (unsigned)(s[2] / (s_ * s_) * 31 / 255 + .5f); unsigned short p = (unsigned short)(r << 11 | g << 5 | b); fwrite(&p, 2, 1, f); }
    fclose(f); }
    return 0;
}
int cmp(const void *a, const void *b) { const float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
