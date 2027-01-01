/* 2026-12-31: a black picture in a fight (the owner's build 45, Wonderland aw02, report 17: Sora's every bone "no number", 27,991 triangles drawn and only the
 * portraits seen).  The PS2's processor has no such thing as "not a number": 0 / 0 is its largest number there, here it is none, and whatever is worked out
 * from one is none as well.  In that log an enemy's place went first (a model of 126 bones, picture 8802), Sora's some 38 s later, and the camera follows him.
 *
 * The Vita's version keeps watch for this (host/vita/keys/keys_game.c nanwatch=, docs/black-after-scenes.md); the 3DS had none of it.  The same here: every
 * character is asked once a frame whether its place and direction are numbers; the words of its record that have become none get back what they last were,
 * and the log says which they were.  Sora, the view and the field camera's state are kept every picture, the others in turn (a quarter of them a picture:
 * 1,200 bytes each).  Nothing is changed while all are numbers.
 *   KH1_N3DS_NANWATCH=0 off, 1 only told of, 2 (as it comes) put back
 *   KH1_N3DS_NANTEST=frame,who[,times]: a test, the place and direction of character who (-1 Sora, -2 the first enemy) made none from that frame on */
#define NW_ACTORS 96u
#define NW_WORDS (0x4B0 / 4)
extern u8 D_002C64A0[], D_00362400[], D_00575810[];
extern u8 *D_002E26A0[];
extern float D_002E2780[4], D_002E2790[4];
extern s32 D_0037A378, D_002BC128, D_002BC130;
static u32 *nw_kept[NW_ACTORS]; /* NW_WORDS each, taken when a character first stands there: all 96 at once were 115 KiB, and the world map lost its background for them (the test with 2.5 MiB less) */
static bool nw_room(unsigned i) { return nw_kept[i] || (nw_kept[i] = malloc(NW_WORDS * 4)) != NULL; }
static u8 nw_have[NW_ACTORS];
static u32 nw_view[8], nw_cam0[0x340 / 4], nw_cam1[0x200 / 4], nw_cam_have;
static u32 nw_told, nw_back[2]; /* lines written; frames put back: Sora's, the others' */
static inline bool nw_none(u32 w) { return (w & 0x7F800000u) == 0x7F800000u && (w & 0x7FFFFFu); }
static inline bool nw_place_none(const u32 *a) { unsigned k; for (k = 4; k < 16; k++) if (nw_none(a[k])) return true; return false; }
static void nw_words_back(u32 *a, const u32 *kept, unsigned n, unsigned *back) {
    unsigned k;
    for (k = 0; k < n; k++) if (nw_none(a[k]) && !nw_none(kept[k])) { a[k] = kept[k]; ++*back; }
}
static void nw_tell(unsigned long frame, unsigned i, const u32 *a, const char *who) {
    extern u32 kh1_ee_math_n[2], kh1_ee_math_nan[2];
    const u8 *info = *(u8 *const *)((const u8 *)a + 0x130), *st = *(u8 *const *)((const u8 *)a + 0x6C);
    const u32 *kept = nw_kept[i];
    char b[1100];
    unsigned k, m = 0;
    int n = snprintf(b, sizeof b, "kh1-nan: frame %lu, room %d %d: character %u (%s, kind %d, life %d) has no place; its words that are none (what they were):",
                     frame, (int)D_002BC128, (int)D_002BC130, i, who, info ? *(const u16 *)(info + 0x4C) : -1, st ? (int)*(const s32 *)(st + 0x3C) : -1);
    for (k = 0; k < NW_WORDS && n < (int)sizeof b - 40; k++)
        if (nw_none(a[k]) && (!nw_have[i] || !nw_none(kept[k]))) {
            float f = 0;
            if (nw_have[i]) memcpy(&f, &kept[k], 4);
            if (m++ < 60) n += snprintf(b + n, sizeof b - (size_t)n, " %x:%.4g", k * 4, (double)f);
        }
    printf("%s (%u words)%s; events %x; arc functions beyond 1 so far %u and %u, %u and %u of them of none\n", b, m, nw_have[i] ? "" : "; none kept before", (unsigned)D_0037A378,
           (unsigned)kh1_ee_math_n[0], (unsigned)kh1_ee_math_n[1], (unsigned)kh1_ee_math_nan[0], (unsigned)kh1_ee_math_nan[1]);
}
/* a step of a character's own frame (src/obj/objtask.nostrict.c func_00137ea8) made its place or direction none: said, and put back at once */
static int nw_way = 2;
void kh1_nan_step(void *o, const u32 *was, s32 step) {
    static const char *const what[16] = { "before its own", "137990 or 137a20", "137db0 (held by another)", "1375d8", "its own thinking (f408)", "131b50 (its moves)", "1342c8", "137748",
                                          "its own function", "14fe48 (looking at another)", "137cf8", "137d40", "1441b8", "136d38 (its pose)", "137c70", "12c760" };
    static u32 told, seen;
    u32 *a = o;
    const unsigned i = (unsigned)((u8 *)o - D_002C64A0) / 0x4B0;
    unsigned k;
    if (!nw_way) return;
    if (told < 40 && i < NW_ACTORS) {
        told++;
        printf("kh1-nan: step %d of character %u's frame, %s:", (int)step, i, what[step & 15]);
        for (k = 0; k < 12; k++) if (nw_none(a[4 + k])) { float f; memcpy(&f, &was[k], 4); printf(" %x:%.6g", 16 + k * 4, (double)f); }
        printf("; first a word of %08x\n", (unsigned)a[4]);
        if (seen < 12) { seen++; nw_tell(now_frame, i, a, (u8 *)o == D_002E26A0[0] ? "Sora" : (a[0x374 / 4] >> 5 & 3) == 2 ? "an enemy" : "a friend or thing"); }
    }
    if (nw_way < 2) return;
    for (k = 0; k < 12; k++) if (nw_none(a[4 + k])) {
        if (!nw_none(was[k])) a[4 + k] = was[k];
        else if (i < NW_ACTORS && nw_have[i] && !nw_none(nw_kept[i][4 + k])) a[4 + k] = nw_kept[i][4 + k];
    }
}
/* a test build (tools/n3ds/profiled.py, NANWHO=1): who hands these a number that is none */
static void nw_who(const char *what, const void *ra, float a, float b, float c) {
    static struct { const void *ra; const char *what; unsigned n; } seen[64];
    unsigned i;
    if (a == a && b == b && c == c) return;
    for (i = 0; i < 64 && seen[i].ra && (seen[i].ra != ra || seen[i].what != what); i++) ;
    if (i == 64) return;
    seen[i].ra = ra; seen[i].what = what;
    if (seen[i].n++ < 3) printf("kh1-who: frame %lu: %s of %g %g %g, asked from %08lx\n", now_frame, what, (double)a, (double)b, (double)c, (unsigned long)ra);
}
#define NW_RA __builtin_return_address(0)
float __real_atan2f(float, float) __attribute__((weak)); void __real_sceVu0Normalize(float *, float *) __attribute__((weak)); void __real_func_00121fc4(float *, float *) __attribute__((weak)); void __real_func_00137688(void *, float) __attribute__((weak));
float __wrap_atan2f(float y, float x) { nw_who("atan2f", NW_RA, y, x, 0); return __real_atan2f(y, x); }
void __wrap_sceVu0Normalize(float *d, float *v) { nw_who("a unit vector", NW_RA, v[0], v[1], v[2]); __real_sceVu0Normalize(d, v); nw_who("a unit vector's result", NW_RA, d[0], d[1], d[2]); }
void __wrap_func_00121fc4(float *d, float *v) { nw_who("121fc4", NW_RA, v[0], v[1], v[2]); __real_func_00121fc4(d, v); nw_who("121fc4's result", NW_RA, d[0], d[1], d[2]); }
void __wrap_func_00137688(void *o, float a) { nw_who("137688, a character's facing", NW_RA, a, ((float *)o)[0x150 / 4], 0); __real_func_00137688(o, a); }
static void nw_frame(unsigned long frame) {
    static int way = -1, t_who = -9, t_times;
    static unsigned long t_at;
    static u32 since[NW_ACTORS]; /* the last frame it was told of */
    unsigned i, back = 0;
    bool sora_bad = false;
    if (way < 0) {
        const char *e = getenv("KH1_N3DS_NANWATCH"), *t = getenv("KH1_N3DS_NANTEST");
        way = e ? atoi(e) : 2;
        t_times = 1;
        if (!t || sscanf(t, "%lu,%d,%d", &t_at, &t_who, &t_times) < 2) t_who = -9;
        nw_way = way;
    }
    if (t_who > -9 && frame >= t_at && t_times > 0) { /* the test */
        static const u32 none = 0x7FC00000u;
        for (i = 0; i < NW_ACTORS; i++) {
            u8 *a = D_002C64A0 + i * 0x4B0;
            u64 fl;
            memcpy(&fl, a + 0x370, 8);
            if ((fl & 0x300000000ull) != 0x100000000ull) continue;
            if (t_who == -1 ? a != D_002E26A0[0] : t_who == -2 ? (fl >> 37 & 3) != 2 : (int)i != t_who) continue;
            for (unsigned k = 4; k < 7; k++) memcpy(a + k * 4, &none, 4);
            printf("kh1-nan: a test: frame %lu, character %u made none\n", frame, i);
            t_times--;
            break;
        }
    }
    if (!way) return;
    for (i = 0; i < NW_ACTORS; i++) {
        u32 *a = (u32 *)(void *)(D_002C64A0 + i * 0x4B0), *kept = nw_kept[i];
        const bool sora = (u8 *)a == D_002E26A0[0];
        u32 hi = a[0x374 / 4];
        if ((hi & 3) != 1) { nw_have[i] = 0; continue; } /* (not there) */
        if (!nw_place_none(a)) {
            if ((!nw_have[i] || (sora ? !(frame & 1) : (frame & 1) && ((frame >> 1) + i) % 4 == 0)) && nw_room(i)) { memcpy(nw_kept[i], a, NW_WORDS * 4); nw_have[i] = 1; }
            continue;
        }
        if (nw_told < 24 && (!since[i] || frame - since[i] > 600)) { nw_told++; nw_tell(frame, i, a, sora ? "Sora" : (hi >> 5 & 3) == 2 ? "an enemy" : "a friend or thing"); }
        since[i] = (u32)frame;
        if (sora) sora_bad = true;
        if (way >= 2 && nw_have[i]) { nw_words_back(a, kept, NW_WORDS, &back); nw_back[!sora]++; }
    }
    { /* the view and the field camera's own state */
        u32 v[8];
        bool bad = false;
        memcpy(v, D_002E2780, 16); memcpy(v + 4, D_002E2790, 16);
        for (i = 0; i < 8; i++) if ((i & 3) != 3 && nw_none(v[i])) bad = true;
        if (!bad && !sora_bad) {
            if (!(frame & 1)) {
                memcpy(nw_view, v, sizeof v);
                for (i = 0; i < 0x340 / 4; i++) { u32 w; memcpy(&w, D_00362400 + i * 4, 4); if (!nw_none(w)) nw_cam0[i] = w; }
                for (i = 0; i < 0x200 / 4; i++) { u32 w; memcpy(&w, D_00575810 + i * 4, 4); if (!nw_none(w)) nw_cam1[i] = w; }
                nw_cam_have = 1;
            }
        } else if (nw_cam_have) {
            static unsigned long told;
            unsigned n = 0;
            if (way >= 2) {
                if (bad) { memcpy(D_002E2780, nw_view, 16); memcpy(D_002E2790, nw_view + 4, 16); }
                nw_words_back((u32 *)(void *)D_00362400, nw_cam0, 0x340 / 4, &n);
                nw_words_back((u32 *)(void *)D_00575810, nw_cam1, 0x200 / 4, &n);
            }
            if (!told || frame - told > 600) printf("kh1-nan: frame %lu: the view %s, %u words of the camera's put back\n", frame, bad ? "was none" : "is a number", n);
            told = frame;
        }
    }
    if (frame % 300 == 0 && (nw_back[0] | nw_back[1])) {
        printf("kh1-nan: in the last 300 frames Sora was put back in %u, others %u times\n", (unsigned)nw_back[0], (unsigned)nw_back[1]);
        nw_back[0] = nw_back[1] = 0;
    }
}
