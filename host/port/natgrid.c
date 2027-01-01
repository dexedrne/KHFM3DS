/* The map's cells replayed (include/platform/natgrid.h, docs/native-plan.md "Stage 6, phase 1: the map's cells
 * replayed").  Not part of the PS2 build (it lives outside src/). */
#include "common.h"
#include "platform/natgrid.h"
#include "platform/vu1.h"
#include "platform/vertex.h"
#include "platform/natdraw.h"
#include "../null/bytesame.h" /* 0.0.37: the DIRECTs' exact checks (newlib's memcmp is a C loop on the Vita) */

void *memset(void *, int, __SIZE_TYPE__);
void *memcpy(void *, const void *, __SIZE_TYPE__);
int memcmp(const void *, const void *, __SIZE_TYPE__);

int kh1_natgrid = 2;
u32 kh1_natgrid_runs;
u32 kh1_natgrid_hidden; /* 0.0.52: P2 / P3 cells walked for a batch outside the z planes this frame */
u32 kh1_natgrid_replayed, kh1_natgrid_rbatches, kh1_natgrid_walked, kh1_natgrid_recorded, kh1_natgrid_unkept,
    kh1_natgrid_changed, kh1_natgrid_gone, kh1_natgrid_notready, kh1_natgrid_resets;

#define NG_SLOTS 8192u  /* cells (a room has up to 1024, renderer-spec 4.14; a few rooms' worth before a reset) */
#define NG_PROBE 16u
#define NG_ITEMS 32768u /* DIRECTs and batches, in order */
#define NG_QW 16384u    /* the DIRECTs' qwords */
#define NG_BATCHES 256u /* the most a kept cell has (dh00_03's cells: 6 a cell, at most a few dozen) */

typedef struct {
    const u32 *data;
    u32 qwc, hash, it, nit;
    u8 cl, wl, nb, nd;
    u8 pinned;  /* 0.0.51: its batches' entries kept by pointer (items' pe / pgen), for the lookup key below */
    u8 kind;    /* 0.0.52: its chain's (kh1_vu1_grid_kind: 0 P0's, 1 P2's, 2 P3's) */
    u8 hok;     /* 0.0.62: its words hashed as recorded at least once since it was recorded */
    u8 pok;     /* 0.0.63: its pins were all found live at pdrops */
    u8 solid;   /* (natgridsort2) a P2 cell's batches: 0 not looked at, 1 all without blending (their tag's ABE), 2 not */
    u8 boxed;   /* 2026-12-30: box is its batches' together, those pinned */
    u32 pdrops; /* 0.0.63: natdraw.c's kh1_natvb_map_drops then */
    f32 box[6];
    u32 key[5]; /* the chain's vf31 and F when they were pinned (kh1_vu1_grid_key) */
} NgCell;
/* 2026-12-30: an item in two parts.  A cell found as it was reads only the first, a dozen bytes an item side by side; as one record of 48 bytes the
 * kind, the tw and the entry lay on two lines of memory an item, read three times a cell (the console's First District: 525 cells a picture, the
 * largest part of the game's core) */
typedef struct {
    u32 k;  /* the kind (HK), 0 a DIRECT's qwords (n at qw[off]), 1 a batch, 2 a DIRECT's check (0.0.32: its n words at the cell's word off must be
             * the qwords copied from qw[b]), and n (HN) */
    u32 b;  /* 1: its tw */
    union {
        const void *pe; /* 0.0.51: 1: a batch's entry when its cell was pinned */
        u32 off;        /* 0, 2 */
    } u;
} NgHot;
typedef struct { /* a batch's words, for its lookup and check */
    u32 nv, fmt;
    const u32 *w[4];
    u32 pgen; /* 0.0.51: the pinned entry's number */
} NgItem;
#define HK(h) ((h)->k & 3u)
#define HN(h) ((h)->k >> 2)
#define HKN(kind, n) ((kind) | (u32)(n) << 2)

#ifdef KH1_N3DS /* a big room (Monstro's mouth: more than 1,536 cells started it over 40 times in 300 vblanks): full, it starts again */
#undef NG_SLOTS
#undef NG_ITEMS
#undef NG_QW
#define NG_SLOTS 4096u
#define NG_ITEMS 16384u /* (Atlantica's first room: more than 8,192, and turning the camera there started it over at every turn) */
#define NG_QW 16384u
#endif
static NgCell cells[NG_SLOTS];
static NgHot hot[NG_ITEMS];
static NgItem items[NG_ITEMS];
static u32 qws[NG_QW][4];
static u32 nitem, nqw, ncell;

static void sp_plan_reset(void);
static void cm_reset(void); /* natgridmemo, below */
extern volatile u32 kh1_natvb_map_drops; /* natdraw.c (natgridchain, natgridmemo) */
static u32 cm_epoch;
u32 kh1_natgrid_gen = 1;
void (*kh1_natgrid_before_reset)(void);
void kh1_natgrid_reset(void) {
    kh1_natgrid_flush(); /* (0.0.44: what is held reads the recorded words) */
    if (kh1_natgrid_before_reset) kh1_natgrid_before_reset();
    kh1_natgrid_gen++;
    if (!kh1_natgrid_gen) kh1_natgrid_gen = 1;
    sp_plan_reset();
    cm_reset();
    memset(cells, 0, sizeof cells);
    nitem = nqw = ncell = 0;
    kh1_natgrid_resets++;
}

static u32 slot_of(const u32 *data) {
    u32 a = (u32)(unsigned long)data;
    return (a >> 4) * 2654435761u >> 19 & (NG_SLOTS - 1);
}
static NgCell *find(const u32 *data, u32 qwc) {
    u32 s = slot_of(data), k;
    for (k = 0; k < NG_PROBE; k++) {
        NgCell *c = &cells[(s + k) & (NG_SLOTS - 1)];
        if (!c->data) return 0;
        if (c->data == data && c->qwc == qwc) return c;
    }
    return 0;
}
/* 0.0.61 (config natgridpld=, host KH1_HOST_NATGRIDPLD; docs/native-plan.md "Item A, third"): prefetch hints only, as
 * main's natvbpld: the cell's sampled words four samples ahead, and before the pinned checks every batch's entry and
 * texture packet's words.  0.0.59's Vita log: the checks ~311 ms a landscape window, each sample 128 bytes from the
 * last, a cache miss of its own */
int kh1_natgrid_pld = 1;
/* 0.0.62 (config natgridhash=, host KH1_HOST_NATGRIDHASH; docs/native-plan.md "Item A, fourth"): a cell's words are
 * static map data while no room changes and nothing is read from the disc.  Then each cell's sampled hash is taken one
 * frame in N (the cells in turn: (frame + its slot) % N), not every frame; for NG_QUIET frames after a room change or a
 * disc read, and for a cell not yet hashed since it was recorded, every frame as before.  1: every frame (0.0.61).  The
 * texture packets' words and the pinned entries are still checked every replay */
int kh1_natgrid_hashn = 8;
u32 kh1_natgrid_hashdone, kh1_natgrid_hashskip;
u32 kh1_natgrid_kind_n[3][2]; /* cells replayed one by one, and their items, by the chain's kind */
#define NG_QUIET 60u
unsigned long kh1_host_frame(void);
extern u32 kh1_room_changes;               /* host/null/room.c */
extern unsigned int kh1_host_cd_reads;     /* main.c */
/* one qword in eight (and the last), as natvb's sampled hash (natdraw.c vb_hash): a cell's words are static map data */
static u32 ng_stamp_was = ~0u, ng_stamp_fr;
/* 1 for NG_QUIET frames after a room change or a disc read (natgridhash: every cell hashed then) */
static int ng_quiet(u32 fr) {
    u32 st = kh1_room_changes + kh1_host_cd_reads;
    if (st != ng_stamp_was) {
        ng_stamp_was = st;
        ng_stamp_fr = fr;
    }
    return fr - ng_stamp_fr < NG_QUIET;
}
static u32 hash_of(const u32 *d, u32 qwc) {
    u32 h0 = 0x811C9DC5u ^ qwc, h1 = 0x6A09E667u, i;
    if (kh1_natgrid_pld)
        for (i = 0; i < qwc && i < 32; i += 8) __builtin_prefetch(d + i * 4);
    for (i = 0; i < qwc; i += 8) {
        const u32 *q = d + i * 4;
        if (kh1_natgrid_pld && i + 32 < qwc) __builtin_prefetch(q + 128); /* (4 samples ahead) */
        h0 = (h0 ^ q[0]) * 0x01000193u;
        h1 = (h1 ^ q[1]) * 0x9E3779B1u;
        h0 = (h0 ^ q[2]) * 0x85EBCA6Bu;
        h1 = (h1 ^ q[3]) * 0xC2B2AE35u;
    }
    if (qwc) {
        const u32 *q = d + (qwc - 1) * 4;
        h0 = (h0 ^ q[0] ^ q[2]) * 0x01000193u;
        h1 = (h1 ^ q[1] ^ q[3]) * 0x9E3779B1u;
    }
    return h0 ^ (h1 << 13 | h1 >> 19);
}

/* 0.0.44 (natgrid.h kh1_natgrid_sort): the held batches and texture packets of the chain so far */
int kh1_natgrid_sort = 1;
u32 kh1_natgrid_sflush, kh1_natgrid_sgroups, kh1_natgrid_sbatches, kh1_natgrid_sdirects;
#define SP_B 4096u /* batches held (a Destiny Islands picture: ~1,350 in the opaque chain) */
#define SP_D 2048u /* DIRECTs held */
typedef struct {
    const void *e;
    u32 tw;
    s32 d; /* the DIRECT whose state it is drawn in (an index into sp_d), -1 the chain's state before any */
} SpB;
typedef struct {
    const u32 *q;
    u32 n, h, material;
    s32 g; /* its group: the first DIRECT held with the same words */
} SpD;
static SpB sp_b[SP_B];
static SpD sp_d[SP_D];
static u32 sp_nb, sp_nd;
static s32 sp_cur = -1;
static KH1NatGridOut sp_o;
/* 2026-12-29 (the 3DS port; host KH1_HOST_NATGRIDSORT2): P2's replayed cells held and handed on grouped as P0's are, when no batch
 * of the cell blends (Halloween Town's square: ~680 cells a picture, each with its own texture packet and payload, half of the
 * graphics side's time).  sp_kind: the held cells' chain; a cell with a blended batch is handed on in its place, after the held */
int kh1_natgrid_sort2 = 1;
u32 kh1_natgrid_sort2_n[2]; /* P2 cells held; handed on in the game's order */
static int sp_kind;
static int cell_solid(NgCell *c) {
    u32 i;
    if (!c->solid) {
        c->solid = 1;
        for (i = 0; i < c->nit; i++)
            if (HK(&hot[c->it + i]) == 1 && items[c->it + i].w[0][1] >> 21 & 1) c->solid = 2;
    }
    return c->solid == 1;
}

static u32 sp_hash(const u32 *q, u32 n) {
    u32 h = 0x811C9DC5u ^ n, i;
    for (i = 0; i < n * 4; i++) h = (h ^ q[i]) * 0x01000193u;
    return h;
}
/* 0.0.63 (natgridchain): the groups' first DIRECTs by hash, an open table stamped by the flush (was a walk over every
 * DIRECT held: ~500 a landscape flush, ~130,000 compares) */
#define SP_HT 4096u
static u16 sp_ht[SP_HT];  /* 1 + the group's DIRECT index */
static u32 sp_hstamp[SP_HT], sp_stamp = 1;
/* P2a: intern only immutable recorded DIRECT copies, never live GS state.
 * qws is append-only until reset, which flushes readers before invalidation. */
int kh1_natgrid_plan = 1;
u32 kh1_natgrid_plan_hits, kh1_natgrid_plan_made, kh1_natgrid_plan_batches;
u32 kh1_natgrid_material_hits, kh1_natgrid_material_made;
#define MP_HT 2048u
typedef struct { u32 n, h, id, next; } NgMaterial;
static NgMaterial materials[NG_QW];
static u32 material_bucket[MP_HT];
/* A plan stores only indices into the CURRENT flush. Geometry, matrices, tw,
 * DIRECT contents and queue payloads are never retained by this descriptor. */
static struct {
    u32 valid, nb, nd, ng;
    const void *entry[SP_B];
    s32 direct[SP_B], order[SP_D + 1];
    u32 material[SP_D], perm[SP_B], at[SP_D + 2];
} sp_plan;
static void sp_plan_reset(void) {
    memset(materials, 0, sizeof materials);
    memset(material_bucket, 0, sizeof material_bucket);
    sp_plan.valid = 0;
}
static u32 sp_material(const u32 *q, u32 n, u32 *hash) {
    u32 off = (u32)(q - &qws[0][0]) / 4, x, h;
    NgMaterial *m = &materials[off];
    if (m->n) {
        kh1_natgrid_material_hits++;
        *hash = m->h;
        return m->id;
    }
    h = sp_hash(q, n);
    m->n = n; m->h = h; m->id = off + 1;
    for (x = material_bucket[h & (MP_HT - 1)]; x; x = materials[x - 1].next) {
        NgMaterial *c = &materials[x - 1];
        if (c->h == h && c->n == n && kh1_bytes_same(qws[x - 1], q, n * 16)) {
            m->id = c->id;
            break;
        }
    }
    /* Only canonical copies participate in the collision chain. */
    if (!x) {
        m->next = material_bucket[h & (MP_HT - 1)];
        material_bucket[h & (MP_HT - 1)] = off + 1;
    }
    kh1_natgrid_material_made++;
    *hash = h;
    return m->id;
}
/* a group's batches by their entries' addresses, those alike in the order they came (as the insertion that was here left them): the addresses side by side, runs of
 * eight put in order, then joined two and two.  While the camera turns a group has hundreds in no order, and each was carried past half of the others */
static void sp_order(u32 *p, u32 n) {
    static u32 ka[SP_B], kb[SP_B], pb[SP_B];
    u32 *k = ka, *q = kb, *a = p, *b = pb, i, j, s, w;
    if (n < 2) return;
    for (i = 0; i < n; i++) ka[i] = (u32)(unsigned long)sp_b[p[i]].e;
    for (i = 1; i < n && ka[i - 1] <= ka[i]; i++) ;
    if (i == n) return;
    for (s = 0; s < n; s += 8) {
        const u32 e = s + 8 < n ? s + 8 : n;
        for (i = s + 1; i < e; i++) {
            const u32 x = k[i], v = a[i];
            for (j = i; j > s && k[j - 1] > x; j--) { k[j] = k[j - 1]; a[j] = a[j - 1]; }
            k[j] = x;
            a[j] = v;
        }
    }
    for (w = 8; w < n; w *= 2) {
        u32 *t;
        for (s = 0; s < n; s += 2 * w) {
            const u32 m = s + w < n ? s + w : n, e = s + 2 * w < n ? s + 2 * w : n;
            u32 l = s, r = m, o = s;
            while (l < m && r < e) {
                if (k[r] < k[l]) { q[o] = k[r]; b[o++] = a[r++]; }
                else { q[o] = k[l]; b[o++] = a[l++]; }
            }
            for (; l < m; l++) { q[o] = k[l]; b[o++] = a[l]; }
            for (; r < e; r++) { q[o] = k[r]; b[o++] = a[r]; }
        }
        t = k; k = q; q = t;
        t = a; a = b; b = t;
    }
    if (a != p) memcpy(p, a, n * sizeof *p);
}
static void sp_plan_prepare(s32 lastg) {
    static u32 counts[SP_D + 1], next[SP_D + 1];
    static u8 seen[SP_D + 1];
    u32 i, k, ng = 0, sum = 0;
    int hit = sp_plan.valid && sp_plan.nb == sp_nb && sp_plan.nd == sp_nd;
    for (i = 0; hit && i < sp_nb; i++)
        if (sp_plan.entry[i] != sp_b[i].e || sp_plan.direct[i] != sp_b[i].d) hit = 0;
    for (i = 0; hit && i < sp_nd; i++)
        if (sp_plan.material[i] != sp_d[i].material) hit = 0;
    if (hit) {
        kh1_natgrid_plan_hits++;
        kh1_natgrid_plan_batches += sp_nb;
        return;
    }
    memset(seen, 0, sp_nd + 1);
    memset(counts, 0, (sp_nd + 1) * sizeof counts[0]);
    for (i = 0; i < sp_nb; i++) {
        s32 g = sp_b[i].d < 0 ? -1 : sp_d[sp_b[i].d].g;
        counts[g + 1]++;
        if (!seen[g + 1] && g != lastg) {
            seen[g + 1] = 1;
            sp_plan.order[ng++] = g;
        }
    }
    if (sp_nb) sp_plan.order[ng++] = lastg;
    for (k = 0; k < ng; k++) {
        s32 g = sp_plan.order[k];
        sp_plan.at[k] = next[g + 1] = sum;
        sum += counts[g + 1];
    }
    sp_plan.at[ng] = sum;
    for (i = 0; i < sp_nb; i++) {
        s32 g = sp_b[i].d < 0 ? -1 : sp_d[sp_b[i].d].g;
        sp_plan.perm[next[g + 1]++] = i;
        sp_plan.entry[i] = sp_b[i].e;
        sp_plan.direct[i] = sp_b[i].d;
    }
    for (k = 0; k < ng; k++) sp_order(sp_plan.perm + sp_plan.at[k], sp_plan.at[k + 1] - sp_plan.at[k]);
    for (i = 0; i < sp_nd; i++) sp_plan.material[i] = sp_d[i].material;
    sp_plan.nb = sp_nb; sp_plan.nd = sp_nd; sp_plan.ng = ng; sp_plan.valid = 1;
    kh1_natgrid_plan_made++;
}
static void sp_direct(const u32 *q, u32 n) {
    SpD *d = &sp_d[sp_nd];
    u32 i, k;
    d->q = q;
    d->n = n;
    d->material = 0;
    if (kh1_natgrid_plan && kh1_natgrid_chain) d->material = sp_material(q, n, &d->h);
    else d->h = sp_hash(q, n);
    d->g = (s32)sp_nd;
    if (kh1_natgrid_chain) {
        for (k = d->h & (SP_HT - 1);; k = (k + 1) & (SP_HT - 1)) {
            if (sp_hstamp[k] != sp_stamp) { /* a free slot: this DIRECT starts a group */
                sp_hstamp[k] = sp_stamp;
                sp_ht[k] = (u16)(sp_nd + 1);
                break;
            }
            i = sp_ht[k] - 1u;
            if (sp_d[i].h == d->h && sp_d[i].n == n &&
                (d->material ? sp_d[i].material == d->material : kh1_bytes_same(sp_d[i].q, q, n * 16))) {
                d->g = (s32)i;
                break;
            }
        }
    } else
        for (i = 0; i < sp_nd; i++) /* (a few dozen distinct a room: the first with the same words) */
            if (sp_d[i].g == (s32)i && sp_d[i].h == d->h && sp_d[i].n == n && kh1_bytes_same(sp_d[i].q, q, n * 16)) {
                d->g = (s32)i;
                break;
            }
    sp_cur = (s32)sp_nd++;
    kh1_natgrid_sdirects++;
}

/* 0.0.59 (natgrid.h kh1_natgrid_merge): the P2 / P3 run being held, the DIRECT it is drawn after */
int kh1_natgrid_merge = 1;
u32 kh1_natgrid_mcells, kh1_natgrid_mdirects, kh1_natgrid_mruns, kh1_natgrid_us[3];
#define M_MAX 240u /* (grid_draw_run23's payload: 2 + 2n + 24 qwords) */
static const void *m_e[M_MAX];
static u32 m_tw[M_MAX], m_n, m_dn;
static const u32 *m_dq; /* the last DIRECT handed in this chain (its qwords in qws), 0 none */
static KH1NatGridOut m_o;
static int m_kind = -1;
static void m_flush(void) {
    int k = kh1_vu1_grid_kind;
    u32 t0;
    if (!m_n) return;
    t0 = kh1_vu1_clock ? kh1_vu1_clock() : 0;
    kh1_vu1_grid_kind = m_kind;
    m_o.path1(m_o.ctx, m_n);
    kh1_vu1_grid_draw_run(m_e, m_tw, m_n);
    kh1_vu1_grid_kind = k;
    kh1_natgrid_runs++;
    kh1_natgrid_mruns++;
    m_n = 0;
    if (kh1_vu1_clock) kh1_natgrid_us[2] += kh1_vu1_clock() - t0;
}

/* 2026-11-15 (natgrid.h kh1_natgrid_memo; docs/dma-walks-2.md): P0's chain handed on from the list kept for the same
 * cells.  A slot keeps what one run of replayed cells put (the run's cells by address and length, with their slots'
 * hashes; every texture packet's words' place and recorded copy; the flush's groups: each DIRECT, its batches' entries
 * and tw in the order handed on; the DIRECT handed on last; the STCYCL and counts left) and what it rests on: natgrid's
 * generation, natdraw.c's count of map entries dropped (the cells' pins trusted under it), the chain's key (vf31, F)
 * and cm_epoch, which moves whenever a cell is recorded, pinned again or found changed */
int kh1_natgrid_memo = 1;
u32 kh1_natgrid_memo_hits, kh1_natgrid_memo_cells, kh1_natgrid_memo_batches, kh1_natgrid_memo_made,
    kh1_natgrid_memo_miss[4], kh1_natgrid_memo_chk, kh1_natgrid_memo_bad;
#define CM_SLOTS 4u
#define CM_CELLS 1024u /* (a room has up to 1024 cells) */
#define CM_TEX SP_D
typedef struct {
    const u32 *src, *rec;
    u32 n;
} CmTex;
typedef struct {
    const u32 *q;
    u32 n, count;
} CmGrp;
typedef struct {
    u32 valid, ncell, h, used;
    u32 gen, drops, epoch, key[5];
    u32 cl, wl, nb, nd, ntex, ng, ne, nsd, tail_n;
    const u32 *tail_q;
    const u32 *data[CM_CELLS];
    u32 qwc[CM_CELLS], hash[CM_CELLS];
    u16 slot[CM_CELLS];
    CmTex tex[CM_TEX];
    CmGrp grp[SP_D + 1];
    const void *e[SP_B];
    u32 tw[SP_B];
} NgMemo;
static NgMemo cm[CM_SLOTS], cm_tmp;
static NgMemo *cm_chk; /* check mode: the kept list this chain would have been handed on from */
static int cm_on;      /* the run being replayed is being kept (into cm_tmp) */
static u32 cm_expect, cm_n, cm_h, cm_use;
static void cm_reset(void) {
    u32 k;
    for (k = 0; k < CM_SLOTS; k++) cm[k].valid = 0;
    cm_on = 0;
    cm_chk = 0;
    cm_epoch++;
}
static const u32 *cm_data[CM_CELLS];
static u32 cm_qwc[CM_CELLS];
extern int kh1_vu1_nd0_near __attribute__((weak)); /* vu1_draw.h (weak: the tests without it) */

/* a P0 cell just replayed and held, noted for the list being kept: only from trusted pins, in the run's order */
static void cm_cell(const NgCell *c, const u32 *data, u32 qwc, int pinned, const u32 *key) {
    u32 i;
    if (!pinned || kh1_natgrid_pin != 1 || !c->pok || c->pdrops != kh1_natvb_map_drops || !c->hok || cm_n >= cm_expect ||
        cm_data[cm_n] != data || cm_qwc[cm_n] != qwc) {
        cm_on = 0;
        return;
    }
    for (i = 0; i < c->nit; i++) {
        const NgHot *t = &hot[c->it + i];
        CmTex *x;
        if (HK(t) != 2) continue;
        if (cm_tmp.ntex == CM_TEX) {
            cm_on = 0;
            return;
        }
        x = &cm_tmp.tex[cm_tmp.ntex++];
        x->src = data + t->u.off;
        x->rec = qws[t->b];
        x->n = HN(t);
    }
    cm_tmp.slot[cm_n] = (u16)(c - cells);
    cm_tmp.hash[cm_n] = c->hash;
    cm_tmp.cl = c->cl;
    cm_tmp.wl = c->wl;
    cm_tmp.nb += c->nb;
    cm_tmp.nd += c->nd;
    memcpy(cm_tmp.key, key, sizeof cm_tmp.key);
    cm_n++;
}
/* the run's flush is over: cm_tmp kept in a slot (check mode: compared with the list the chain would have come from) */
static void cm_store(void) {
    NgMemo *m = 0;
    u32 k, n = cm_expect;
    if (cm_chk) {
        m = cm_chk;
        cm_chk = 0;
        kh1_natgrid_memo_chk++;
        if (m->ng != cm_tmp.ng || m->ne != cm_tmp.ne || m->cl != cm_tmp.cl || m->wl != cm_tmp.wl || m->nb != cm_tmp.nb ||
            m->nd != cm_tmp.nd || m->nsd != cm_tmp.nsd || m->tail_q != cm_tmp.tail_q || m->tail_n != cm_tmp.tail_n ||
            m->ntex != cm_tmp.ntex || memcmp(m->grp, cm_tmp.grp, m->ng * sizeof m->grp[0]) ||
            memcmp(m->e, cm_tmp.e, m->ne * sizeof m->e[0]) || memcmp(m->tw, cm_tmp.tw, m->ne * sizeof m->tw[0]) ||
            memcmp(m->tex, cm_tmp.tex, m->ntex * sizeof m->tex[0]))
            kh1_natgrid_memo_bad++;
        m->used = ++cm_use;
        return;
    }
    for (k = 0; k < CM_SLOTS; k++) /* the slot of the same cells (its list stale), else a free one, else the oldest used */
        if (cm[k].h == cm_h && cm[k].ncell == n && !memcmp(cm[k].data, cm_data, n * sizeof cm_data[0]) &&
            !memcmp(cm[k].qwc, cm_qwc, n * sizeof cm_qwc[0])) {
            m = &cm[k];
            break;
        }
    for (k = 0; !m && k < CM_SLOTS; k++)
        if (!cm[k].valid) m = &cm[k];
    if (!m)
        for (m = &cm[0], k = 1; k < CM_SLOTS; k++)
            if (cm[k].used < m->used) m = &cm[k];
    m->ncell = n;
    m->h = cm_h;
    m->used = ++cm_use;
    m->gen = kh1_natgrid_gen;
    m->drops = kh1_natvb_map_drops;
    m->epoch = cm_epoch;
    memcpy(m->key, cm_tmp.key, sizeof m->key);
    m->cl = cm_tmp.cl; m->wl = cm_tmp.wl; m->nb = cm_tmp.nb; m->nd = cm_tmp.nd;
    m->ntex = cm_tmp.ntex; m->ng = cm_tmp.ng; m->ne = cm_tmp.ne; m->nsd = cm_tmp.nsd;
    m->tail_q = cm_tmp.tail_q; m->tail_n = cm_tmp.tail_n;
    memcpy(m->data, cm_data, n * sizeof cm_data[0]);
    memcpy(m->qwc, cm_qwc, n * sizeof cm_qwc[0]);
    memcpy(m->hash, cm_tmp.hash, n * sizeof m->hash[0]);
    memcpy(m->slot, cm_tmp.slot, n * sizeof m->slot[0]);
    memcpy(m->tex, cm_tmp.tex, m->ntex * sizeof m->tex[0]);
    memcpy(m->grp, cm_tmp.grp, m->ng * sizeof m->grp[0]);
    memcpy(m->e, cm_tmp.e, m->ne * sizeof m->e[0]);
    memcpy(m->tw, cm_tmp.tw, m->ne * sizeof m->tw[0]);
    m->valid = 1;
    kh1_natgrid_memo_made++;
}
u32 kh1_natgrid_memo_chain(const u32 (*tags)[2], u32 from, u32 ntags, const KH1NatGridOut *o, u32 *cl, u32 *wl, u32 *nb,
                           u32 *nd) {
    u32 n = 0, i, j, k, h = 0x811C9DC5u, key[5], fr, nh = 0, t0, t1;
    int quiet;
    NgMemo *m = 0;
    cm_on = 0;
    cm_chk = 0;
    if (!kh1_natgrid_memo || kh1_natgrid != 2 || !kh1_natgrid_sort || !kh1_natgrid_plan || !kh1_natgrid_chain ||
        kh1_natgrid_pin != 1 || kh1_vu1_grid_kind || (&kh1_vu1_nd0_near && (kh1_vu1_nd0_near & 4)) || sp_nb || sp_nd)
        return 0;
    for (i = from; i < ntags; i++, n++) { /* the run of cells: REFs with words */
        const u32 *t = (const u32 *)(unsigned long)tags[i][0];
        u32 q = t[0] & 0xFFFF;
        if (tags[i][1] != 3 || !q) break;
        if (n == CM_CELLS) return 0;
        cm_data[n] = (const u32 *)(unsigned long)t[1];
        cm_qwc[n] = q;
        h = (h ^ t[1]) * 0x01000193u;
        h = (h ^ q) * 0x01000193u;
    }
    if (!n) return 0;
    t0 = kh1_vu1_clock ? kh1_vu1_clock() : 0;
    for (k = 0; k < CM_SLOTS; k++)
        if (cm[k].valid && cm[k].h == h && cm[k].ncell == n && !memcmp(cm[k].data, cm_data, n * sizeof cm_data[0]) &&
            !memcmp(cm[k].qwc, cm_qwc, n * sizeof cm_qwc[0])) {
            m = &cm[k];
            break;
        }
    if (!m) {
        kh1_natgrid_memo_miss[0]++;
        goto keep;
    }
    if (!kh1_vu1_grid_ready()) {
        kh1_natgrid_memo_miss[3]++;
        goto keep;
    }
    kh1_vu1_grid_key(key);
    if (m->gen != kh1_natgrid_gen || m->drops != kh1_natvb_map_drops || m->epoch != cm_epoch ||
        memcmp(key, m->key, sizeof key)) {
        m->valid = 0;
        kh1_natgrid_memo_miss[1]++;
        goto keep;
    }
    /* each cell's sampled hash on natgridhash's frames, every texture packet's words every time, as the replays check */
    fr = (u32)kh1_host_frame();
    quiet = ng_quiet(fr);
    for (i = 0; i < n; i++)
        if (kh1_natgrid_hashn <= 1 || quiet || (fr + m->slot[i]) % (u32)kh1_natgrid_hashn == 0) {
            if (m->hash[i] != hash_of(cm_data[i], cm_qwc[i])) goto changed;
            nh++;
        }
    for (i = 0; i < m->ntex; i++) {
        const CmTex *x = &m->tex[i];
        if (kh1_natgrid_pld && i + 4 < m->ntex) __builtin_prefetch(x[4].src);
        if (!kh1_bytes_same(x->src, x->rec, x->n * 4)) goto changed;
    }
    if (kh1_natgrid_memo == 2) { /* check mode: the replays as before, their flush compared with this list */
        cm_chk = m;
        goto keep;
    }
    t1 = kh1_vu1_clock ? kh1_vu1_clock() : 0;
    kh1_vif1_code(0x01000000u | m->wl << 8 | m->cl); /* STCYCL as the last cell's words leave it */
    for (k = i = 0; k < m->ng; k++) {
        const CmGrp *g = &m->grp[k];
        if (g->q) o->direct(o->ctx, g->q, g->n);
        for (j = 0; j < g->count; j += 2000) {
            u32 c2 = g->count - j < 2000 ? g->count - j : 2000;
            o->path1(o->ctx, c2);
            kh1_vu1_grid_draw_run(m->e + i + j, m->tw + i + j, c2);
            kh1_natgrid_runs++;
        }
        i += g->count;
    }
    if (m->tail_q) o->direct(o->ctx, m->tail_q, m->tail_n);
    m->used = ++cm_use;
    *cl = m->cl;
    *wl = m->wl;
    *nb = m->nb;
    *nd = m->nd;
    kh1_natgrid_memo_hits++;
    kh1_natgrid_memo_cells += n;
    kh1_natgrid_memo_batches += m->nb;
    kh1_natgrid_replayed += n; /* (the replays' and the flush's counts, as they would have counted) */
    kh1_natgrid_rbatches += m->nb;
    kh1_natgrid_pinhits += n;
    kh1_natgrid_pinskip += n;
    kh1_natgrid_hashdone += nh;
    kh1_natgrid_hashskip += n - nh;
    kh1_natgrid_sflush++;
    kh1_natgrid_sgroups += m->ng;
    kh1_natgrid_sbatches += m->ne;
    kh1_natgrid_sdirects += m->nsd;
    kh1_natgrid_material_hits += m->nsd;
    kh1_natgrid_plan_hits++;
    kh1_natgrid_plan_batches += m->ne;
    if (kh1_vu1_clock) {
        kh1_natgrid_us[0] += (t1 - t0 + 2) / 4; /* (the log's checks are 1 cell in 4, x4) */
        kh1_natgrid_us[2] += kh1_vu1_clock() - t1;
    }
    return n;
changed: /* (the replays find which cell and walk it) */
    m->valid = 0;
    kh1_natgrid_memo_miss[2]++;
keep:
    { /* 2026-12-30: a list is kept once the same cells have come twice: while the camera turns no run comes back, and storing each cost the game's
       * core up to a millisecond a picture for nothing */
        static u32 seen_h[CM_SLOTS], seen_n[CM_SLOTS], seen_at;
        for (k = 0; k < CM_SLOTS && !(seen_h[k] == h && seen_n[k] == n); k++) ;
        if (k == CM_SLOTS) {
            seen_h[seen_at] = h;
            seen_n[seen_at] = n;
            seen_at = (seen_at + 1) % CM_SLOTS;
            return 0;
        }
    }
    cm_on = 1;
    cm_expect = n;
    cm_n = 0;
    cm_h = h;
    cm_tmp.ntex = cm_tmp.nb = cm_tmp.nd = 0;
    return 0;
}

/* 2026-12-30 (host KH1_HOST_NATGRIDP3: 0 the game's order, 1 by rectangles alone, 2 the default): P3's replayed cells held too and handed on by material.
 * They are see-through, so two of their batches may change places only where they cover no pixel both: Atlantica's floor is some 800 pieces of six
 * triangles in 45 materials laid over each other, sent a cell at a time, a material each.  As natmap.c's natp3sort (which wants a whole room in
 * memory): each batch, in the game's order, joins the latest run of its material that it can reach past batches it does not touch.  Neighbours on a
 * floor touch in their rectangles though not on the screen, so where the rectangles meet their triangles are asked (sides shared do not count: a pixel
 * on one is one triangle's).  A batch with a corner behind the eye passes nothing and nothing passes it */
int kh1_natgrid_p3 = 2;
u32 kh1_natgrid_p3_n[4]; /* batches, their runs in the game's order, the runs handed on, pairs asked by their triangles */
#define P3_B 1536u    /* batches held */
#define P3_TRI 3072u  /* triangles placed on the screen a flush */
#define P3_LOOK 96u   /* runs looked back over */
#define P3_ONE 256      /* a unit of the screen in the whole numbers the places are kept in: this processor's floats are slow to compare */
#define P3_NEAR 4       /* sides this close (a 64th) only touch */
#define P3_PAIRS 900u   /* two batches of more pairs of triangles than this are taken to meet */
int kh1_vu1_map23_rect(const f32 *box, f32 *r) __attribute__((weak));
int kh1_vu1_map23_screen(const void *verts, const u16 *ix, u32 n, f32 (*out)[2]) __attribute__((weak));
u32 kh1_natvb3_tris(const KH1NatVb *e, const KH1GpuVert **v, const u16 **ix) __attribute__((weak));
u32 kh1_natvb3_corners(const KH1NatVb *e) __attribute__((weak));
int kh1_vu1_map23_around(const f32 *box, f32 one, s32 *r) __attribute__((weak));
int kh1_vu1_map23_places(const void *verts, u32 n, f32 one, s32 (*out)[2]) __attribute__((weak));
typedef struct { s32 p[3][2]; s16 box[4]; } P3Tri; /* turned one way round; the box in whole units, outwards */
typedef struct {
    s32 r[P3_B][4], rr[P3_B][4];    /* a batch's rectangle, a run's */
    s32 g[P3_B];                    /* a run's material */
    u16 next[P3_B], first[P3_B], last[P3_B], tri[P3_B], ntri[P3_B]; /* a run's batches; a batch's triangles (tri 0xFFFF: not placed) */
    u8 inf[P3_B], rinf[P3_B];
    P3Tri t[P3_TRI];
} P3Work;
static P3Work *p3;
static u32 p3_ntri;
static int p3_on(void) {
    static int asked;
    if (!asked) {
        extern char *getenv(const char *);
        extern int atoi(const char *);
        extern void *malloc(__SIZE_TYPE__);
        const char *v = getenv("KH1_HOST_NATGRIDP3");
        asked = 1;
        if (v) kh1_natgrid_p3 = atoi(v);
#ifndef KH1_N3DS
        if (!v) kh1_natgrid_p3 = 0; /* (natmap has its own) */
#endif
        if (!kh1_vu1_map23_around || !kh1_vu1_map23_places || !kh1_natvb3_tris || !kh1_natvb3_corners) kh1_natgrid_p3 = 0;
        if (kh1_natgrid_p3 && !(p3 = (P3Work *)malloc(sizeof *p3))) kh1_natgrid_p3 = 0;
    }
    return kh1_natgrid_p3 != 0;
}
/* batch i as it is held: its rectangle by the chain's matrix (worked out: its cell was found replayable by it) */
static void p3_hold(u32 i) {
    s32 *r = p3->r[i];
    p3->tri[i] = 0xFFFF;
    p3->inf[i] = !kh1_vu1_map23_around(kh1_natvb3_box_of((const KH1NatVb *)sp_b[i].e), P3_ONE, r);
    if (p3->inf[i]) r[0] = r[1] = r[2] = r[3] = 0;
}
/* its triangles on the screen, the first time they are asked for; 0 no room for them */
static int p3_place(u32 i) {
    static s32 at[1024][2];
    const KH1GpuVert *v;
    const u16 *ix;
    u32 n, k, q, m = 0;
    if (p3->tri[i] != 0xFFFF) return 1;
    n = kh1_natvb3_tris((const KH1NatVb *)sp_b[i].e, &v, &ix) / 3;
    if (p3_ntri + n > P3_TRI) return 0;
    q = kh1_natvb3_corners((const KH1NatVb *)sp_b[i].e);
    if (q > 1024 || !kh1_vu1_map23_places(v, q, P3_ONE, at)) return 0;
    for (k = 0; k < n; k++) {
        P3Tri *t = &p3->t[p3_ntri + m];
        s32 lo[2], hi[2];
        s64 a;
        for (q = 0; q < 3; q++) t->p[q][0] = at[ix[k * 3 + q]][0], t->p[q][1] = at[ix[k * 3 + q]][1];
        a = (s64)(t->p[1][0] - t->p[0][0]) * (t->p[2][1] - t->p[0][1]) - (s64)(t->p[1][1] - t->p[0][1]) * (t->p[2][0] - t->p[0][0]);
        if (!a) continue; /* (covers nothing) */
        if (a < 0) for (q = 0; q < 2; q++) { const s32 x = t->p[1][q]; t->p[1][q] = t->p[2][q]; t->p[2][q] = x; }
        for (q = 0; q < 2; q++) {
            lo[q] = hi[q] = t->p[0][q];
            if (t->p[1][q] < lo[q]) lo[q] = t->p[1][q];
            if (t->p[1][q] > hi[q]) hi[q] = t->p[1][q];
            if (t->p[2][q] < lo[q]) lo[q] = t->p[2][q];
            if (t->p[2][q] > hi[q]) hi[q] = t->p[2][q];
            t->box[q] = (s16)(lo[q] >> 8);
            t->box[2 + q] = (s16)((hi[q] >> 8) + 1);
        }
        m++;
    }
    p3->tri[i] = (u16)p3_ntri;
    p3->ntri[i] = (u16)m;
    p3_ntri += m;
    return 1;
}
/* a side of triangle a has all of b beyond it */
static int p3_beyond(const P3Tri *a, const P3Tri *b) {
    u32 i;
    for (i = 0; i < 3; i++) {
        const s32 *p = a->p[i], *q = a->p[i == 2 ? 0 : i + 1];
        const s32 dx = q[0] - p[0], dy = q[1] - p[1], e = P3_NEAR * ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy));
        if ((s64)dx * (b->p[0][1] - p[1]) - (s64)dy * (b->p[0][0] - p[0]) <= e && (s64)dx * (b->p[1][1] - p[1]) - (s64)dy * (b->p[1][0] - p[0]) <= e &&
            (s64)dx * (b->p[2][1] - p[1]) - (s64)dy * (b->p[2][0] - p[0]) <= e) return 1;
    }
    return 0;
}
static int p3_apart(const s32 *a, const s32 *b) { return a[2] <= b[0] + P3_NEAR || b[2] <= a[0] + P3_NEAR || a[3] <= b[1] + P3_NEAR || b[3] <= a[1] + P3_NEAR; }
static int p3_touch(u32 i, u32 j) { /* batches i and j, whose rectangles meet: do any of their triangles? */
    const P3Tri *t, *te, *u, *u0, *ue;
    s32 bx[4];
    if (kh1_natgrid_p3 < 2 || !p3_place(i) || !p3_place(j) || p3->ntri[i] * p3->ntri[j] > P3_PAIRS) return 1;
    kh1_natgrid_p3_n[3]++;
    u0 = p3->t + p3->tri[j];
    ue = u0 + p3->ntri[j];
    bx[0] = p3->r[j][0] >> 8; bx[1] = p3->r[j][1] >> 8; bx[2] = (p3->r[j][2] >> 8) + 1; bx[3] = (p3->r[j][3] >> 8) + 1;
    for (t = p3->t + p3->tri[i], te = t + p3->ntri[i]; t < te; t++) {
        const s32 x0 = t->box[0], y0 = t->box[1], x1 = t->box[2], y1 = t->box[3];
        if (x1 <= bx[0] || bx[2] <= x0 || y1 <= bx[1] || bx[3] <= y0) continue;
        for (u = u0; u < ue; u++) {
            if (x1 <= u->box[0] || u->box[2] <= x0 || y1 <= u->box[1] || u->box[3] <= y0) continue;
            if (!p3_beyond(t, u) && !p3_beyond(u, t)) return 1;
        }
    }
    return 0;
}
static void p3_flush(void) {
    static const void *e[P3_B];
    static u32 tw[P3_B];
    u32 i, j, k, n, nr = 0;
    s32 was = -3;
    p3_ntri = 0;
    for (i = 0; i < sp_nb; i++) {
        const s32 g = sp_b[i].d < 0 ? -1 : sp_d[sp_b[i].d].g;
        u32 to = ~0u;
        kh1_natgrid_p3_n[1] += g != was;
        was = g;
        for (k = nr; k-- > 0 && nr - k <= P3_LOOK;) {
            if (p3->g[k] == g) { to = k; break; }
            if (p3->inf[i] || p3->rinf[k]) break;
            if (p3_apart(p3->rr[k], p3->r[i])) continue;
            for (j = p3->first[k]; j != 0xFFFF; j = p3->next[j])
                if (!p3_apart(p3->r[j], p3->r[i]) && p3_touch(i, j)) break;
            if (j != 0xFFFF) break;
        }
        p3->next[i] = 0xFFFF;
        if (to == ~0u) {
            to = nr++;
            p3->g[to] = g;
            p3->first[to] = (u16)i;
            p3->rinf[to] = p3->inf[i];
            memcpy(p3->rr[to], p3->r[i], sizeof p3->rr[to]);
        } else {
            s32 *r = p3->rr[to];
            const s32 *b = p3->r[i];
            p3->next[p3->last[to]] = (u16)i;
            p3->rinf[to] |= p3->inf[i];
            if (b[0] < r[0]) r[0] = b[0];
            if (b[1] < r[1]) r[1] = b[1];
            if (b[2] > r[2]) r[2] = b[2];
            if (b[3] > r[3]) r[3] = b[3];
        }
        p3->last[to] = (u16)i;
    }
    kh1_natgrid_p3_n[0] += sp_nb;
    kh1_natgrid_p3_n[2] += nr;
    for (k = 0; k < nr; k++) {
        const s32 g = p3->g[k];
        for (n = 0, j = p3->first[k]; j != 0xFFFF; j = p3->next[j]) e[n] = sp_b[j].e, tw[n++] = sp_b[j].tw;
        if (g >= 0) sp_o.direct(sp_o.ctx, sp_d[g].q, sp_d[g].n);
        sp_o.path1(sp_o.ctx, n);
        kh1_vu1_grid_draw_run(e, tw, n);
        kh1_natgrid_runs++;
    }
    /* the state the chain leaves is its last DIRECT's */
    if (sp_nd && (!nr || sp_d[sp_nd - 1].g != p3->g[nr - 1])) sp_o.direct(sp_o.ctx, sp_d[sp_nd - 1].q, sp_d[sp_nd - 1].n);
}
void kh1_natgrid_flush(void) {
    int cap = 0, was;
    static const void *e[SP_B];
    static u32 tw[SP_B];
    static s32 grp[SP_B], order[SP_D + 1];
    static u32 gat[SP_D + 2];
    static u8 seen[SP_D + 1];
    s32 lastg;
    u32 i, j, n, k, ng = 0, last_tw, t0;
    { /* 2026-11-13 (natmap.h M4): the native map's held P2 / P3 run first, in its place (weak: tests without natmap.c) */
        extern void kh1_natmap23_flush(void) __attribute__((weak));
        if (kh1_natmap23_flush) kh1_natmap23_flush();
    }
    m_flush(); /* (0.0.59: the held P2 / P3 run first; what comes next may change the GS state) */
    m_dq = 0;
    kh1_vu1_grid_unready(); /* (0.0.63: what comes next may change the VU's state) */
    if (cm_on) { /* natgridmemo: this flush is the run's whole list when every cell of it was replayed and is held */
        cap = cm_n == cm_expect && kh1_natgrid_plan && kh1_natgrid_chain && sp_nb;
        cm_on = 0;
    }
    if (!sp_nb && !sp_nd) return;
    was = kh1_vu1_grid_kind;
    kh1_vu1_grid_kind = sp_kind;
    t0 = kh1_vu1_clock ? kh1_vu1_clock() : 0;
    if (sp_kind == 2) {
        p3_flush();
        goto over;
    }
    kh1_natgrid_sflush++;
    lastg = sp_nb ? (sp_b[sp_nb - 1].d < 0 ? -1 : sp_d[sp_b[sp_nb - 1].d].g) : -2;
    last_tw = sp_nb ? sp_b[sp_nb - 1].tw : 0;
    if (kh1_natgrid_plan && kh1_natgrid_chain) {
        sp_plan_prepare(lastg);
        for (k = 0; k < sp_plan.ng; k++) {
            s32 g = sp_plan.order[k];
            n = sp_plan.at[k + 1] - sp_plan.at[k];
            for (i = 0; i < n; i++) {
                u32 src = sp_plan.perm[sp_plan.at[k] + i];
                e[i] = sp_b[src].e;
                tw[i] = sp_b[src].tw;
            }
            if (g >= 0) sp_o.direct(sp_o.ctx, sp_d[g].q, sp_d[g].n);
            if (g == lastg) tw[n - 1] = last_tw;
            if (cap) {
                CmGrp *cg = &cm_tmp.grp[k];
                u32 at = sp_plan.at[k];
                cg->q = g >= 0 ? sp_d[g].q : 0;
                cg->n = g >= 0 ? sp_d[g].n : 0;
                cg->count = n;
                memcpy(cm_tmp.e + at, e, n * sizeof e[0]);
                memcpy(cm_tmp.tw + at, tw, n * sizeof tw[0]);
            }
            for (i = 0; i < n; i += 2000) {
                u32 m = n - i < 2000 ? n - i : 2000;
                sp_o.path1(sp_o.ctx, m);
                kh1_vu1_grid_draw_run(e + i, tw + i, m);
                kh1_natgrid_runs++;
            }
            kh1_natgrid_sgroups++;
            kh1_natgrid_sbatches += n;
        }
        goto finish;
    }
    /* the groups (-1: the state before the chain's first DIRECT) in the order their first batch came, the last batch's
     * group moved last */
    memset(seen, 0, sp_nd + 1);
    for (i = 0; i < sp_nb; i++) {
        s32 g = grp[i] = sp_b[i].d < 0 ? -1 : sp_d[sp_b[i].d].g;
        if (!seen[g + 1] && g != lastg) {
            seen[g + 1] = 1;
            order[ng++] = g;
        }
    }
    if (sp_nb) order[ng++] = lastg;
    if (kh1_natgrid_chain) { /* (0.0.63: each group's batches in their order, by counts: one pass, not one a group) */
        static u32 cnt[SP_D + 1], at[SP_D + 1];
        u32 sum = 0;
        for (k = 0; k < ng; k++) cnt[order[k] + 1] = 0;
        for (i = 0; i < sp_nb; i++) cnt[grp[i] + 1]++;
        for (k = 0; k < ng; k++) {
            gat[k] = at[order[k] + 1] = sum;
            sum += cnt[order[k] + 1];
        }
        gat[ng] = sum;
        for (i = 0; i < sp_nb; i++) {
            u32 j2 = at[grp[i] + 1]++;
            e[j2] = sp_b[i].e;
            tw[j2] = sp_b[i].tw;
        }
    }
    for (k = 0; k < ng; k++) {
        s32 g = order[k];
        const void **ge = e;
        u32 *gtw = tw;
        if (kh1_natgrid_chain) {
            n = gat[k + 1] - gat[k];
            ge = e + gat[k];
            gtw = tw + gat[k];
        } else
            for (n = 0, i = 0; i < sp_nb; i++)
                if (grp[i] == g) {
                    e[n] = sp_b[i].e;
                    tw[n++] = sp_b[i].tw;
                }
        /* by their entries' addresses (an insertion sort: a state's batches are mostly in order already) */
        for (i = 1; i < n; i++) {
            const void *ke = ge[i];
            u32 kt = gtw[i];
            for (j = i; j > 0 && (const u8 *)ge[j - 1] > (const u8 *)ke; j--) {
                ge[j] = ge[j - 1];
                gtw[j] = gtw[j - 1];
            }
            ge[j] = ke;
            gtw[j] = kt;
        }
        if (g >= 0) sp_o.direct(sp_o.ctx, sp_d[g].q, sp_d[g].n);
        if (g == lastg) gtw[n - 1] = last_tw; /* (the VU's qw48.y after the chain: the last batch's) */
        for (i = 0; i < n; i += 2000) { /* (kh1_vu1_grid_draw_run: one payload up to ~2,045 batches) */
            u32 m = n - i < 2000 ? n - i : 2000;
            sp_o.path1(sp_o.ctx, m);
            kh1_vu1_grid_draw_run(ge + i, gtw + i, m);
            kh1_natgrid_runs++;
        }
        kh1_natgrid_sgroups++;
        kh1_natgrid_sbatches += n;
    }
finish:
    /* the GS state the chain leaves is its last DIRECT's: handed on again unless the last group's is the same */
    if (sp_nd && sp_d[sp_nd - 1].g != lastg) sp_o.direct(sp_o.ctx, sp_d[sp_nd - 1].q, sp_d[sp_nd - 1].n);
    if (cap) {
        cm_tmp.ng = sp_plan.ng;
        cm_tmp.ne = sp_nb;
        cm_tmp.nsd = sp_nd;
        cm_tmp.tail_q = sp_nd && sp_d[sp_nd - 1].g != lastg ? sp_d[sp_nd - 1].q : 0;
        cm_tmp.tail_n = cm_tmp.tail_q ? sp_d[sp_nd - 1].n : 0;
        cm_store();
    }
over:
    sp_nb = sp_nd = 0;
    sp_cur = -1;
    if (!++sp_stamp) { /* (0.0.63: the DIRECTs' table empty for the next flush) */
        memset(sp_hstamp, 0, sizeof sp_hstamp);
        sp_stamp = 1;
    }
    kh1_vu1_grid_kind = was;
    if (kh1_vu1_clock) kh1_natgrid_us[2] += kh1_vu1_clock() - t0;
}

/* 0.0.51 (docs/native-plan.md "Stage 6, phase 2b"; config natgridpin=, host KH1_HOST_NATGRIDPIN): a cell checked once.
 * Each replay looked every batch up in natvbmap (kh1_vu1_grid_find: the key, a bucket walk) and hashed its four unpacks
 * again (kh1_vu1_grid_same), ~1,400 batches a Destiny Islands picture, though the cell's own hash (one qword in eight of
 * its words, which hold those unpacks) was just checked.  A cell whose batches all were found and checked keeps their
 * entries by pointer with their numbers (natdraw.c kh1_natvb0_gen); the next time, with its hash, its texture packets'
 * words and the chain's key (vf31, F) the same, each kept entry still the findable one with that number is its batch's
 * entry, with no lookup or hash.  Any of them not so: the lookups as before, which pin it again.  2: both, and the pinned
 * answer counted against them (kh1_natgrid_pinbad) */
int kh1_natgrid_pin = 1;
u32 kh1_natgrid_pinhits, kh1_natgrid_pinmade, kh1_natgrid_pinbad;
static int replay_find(NgCell *c, const u32 *data, const void **e) {
    u32 i, k;
    for (i = k = 0; i < c->nit; i++) { /* every batch's entry first: a cell is replayed whole or walked */
        const NgHot *h = &hot[c->it + i];
        const NgItem *t = &items[c->it + i];
        if (HK(h) == 2) { /* 0.0.32: a texture packet's words exactly as recorded (the sampled hash can miss them) */
            if (!kh1_bytes_same(data + h->u.off, qws[h->b], HN(h) * 4)) {
                kh1_natgrid_changed++;
                return 0;
            }
            continue;
        }
        if (HK(h) != 1) continue;
        if (!(e[k] = kh1_vu1_grid_find(t->w, t->nv, t->fmt))) {
            kh1_natgrid_gone++;
            return 0;
        }
        if (!kh1_vu1_grid_same(e[k])) { /* 0.0.32: the batch's words checked as the walk's hit checks them */
            kh1_natgrid_changed++;
            return 0;
        }
        if (!kh1_vu1_grid_visible(e[k], t->w[1], t->nv)) { /* 0.0.52: P2 / P3 outside the z planes now (2026-11-10: P0 across
                                                             * the near plane, natp0near) */
            kh1_natgrid_hidden++;
            return 0;
        }
        k++;
    }
    return 1;
}
/* 0.0.63 (natgrid.h kh1_natgrid_chain): a pinned cell whose pins were all found live when natdraw.c's count of map
 * entries taken out of the lookup was what it is now names live, findable entries still: no entry check a batch */
extern volatile u32 kh1_natvb_map_drops; /* natdraw.c */
int kh1_natgrid_chain = 1;
u32 kh1_natgrid_pinskip;
/* 2026-12-30: the pinned batches' bounds together: a cell wholly before the camera is asked once, not a batch at a time (each asked is a line of memory
 * read; the beach's 1,000 were 7 % of the game's core on the console) */
int kh1_vu1_grid_clear(const f32 *bx) __attribute__((weak));
static void cell_box(NgCell *c) {
    u32 i, k, n = 0;
    for (i = 0; i < c->nit; i++) {
        const NgHot *t = &hot[c->it + i];
        const f32 *b;
        if (HK(t) != 1) continue;
        b = kh1_natvb3_box_of((const KH1NatVb *)t->u.pe);
        for (k = 0; k < 3; k++) {
            if (!n || b[k] < c->box[k]) c->box[k] = b[k];
            if (!n || b[3 + k] > c->box[3 + k]) c->box[3 + k] = b[3 + k];
        }
        n++;
    }
    c->boxed = n != 0 && kh1_vu1_grid_clear;
}
static int replay_pinned(NgCell *c, const u32 *data, const u32 *key, const void **e) {
    u32 i, k, drops = kh1_natvb_map_drops;
    int trust = kh1_natgrid_chain && c->pok && c->pdrops == drops;
    if (!c->pinned || memcmp(key, c->key, sizeof c->key)) return 0;
    if (trust) { /* (0.0.63) the texture packets' words, P2 / P3's z planes; the entries as they were */
        const int clear = c->boxed && kh1_vu1_grid_clear(c->box);
        for (i = k = 0; i < c->nit; i++) {
            const NgHot *t = &hot[c->it + i];
            if (HK(t) == 2) {
                if (!kh1_bytes_same(data + t->u.off, qws[t->b], HN(t) * 4)) return 0;
                continue;
            }
            if (HK(t) != 1) continue;
            if (!clear && !kh1_vu1_grid_visible(t->u.pe, items[c->it + i].w[1], items[c->it + i].nv)) return 0; /* (2026-11-10: P0's too) */
            e[k++] = t->u.pe;
        }
        kh1_natgrid_pinskip++;
        return 1;
    }
    if (kh1_natgrid_pld) /* (0.0.61: the entries and the texture packets' words on their way first) */
        for (i = 0; i < c->nit; i++) {
            const NgHot *t = &hot[c->it + i];
            if (HK(t) == 2) __builtin_prefetch(data + t->u.off);
            else if (HK(t) == 1 && t->u.pe) kh1_vu1_grid_prefetch(t->u.pe);
        }
    for (i = k = 0; i < c->nit; i++) {
        const NgHot *h = &hot[c->it + i];
        const NgItem *t = &items[c->it + i];
        if (HK(h) == 2) {
            if (!kh1_bytes_same(data + h->u.off, qws[h->b], HN(h) * 4)) return 0;
            continue;
        }
        if (HK(h) != 1) continue;
        if (!h->u.pe || !kh1_vu1_grid_pinned(h->u.pe, t->pgen)) {
            c->pok = 0;
            return 0;
        }
        if (!kh1_vu1_grid_visible(h->u.pe, t->w[1], t->nv)) { /* (0.0.52: P2 / P3, this frame's view; 2026-11-10: P0's) */
            for (i++; i < c->nit; i++) { /* (0.0.63: the rest's entries checked too, so the pins' state is known) */
                const NgHot *u = &hot[c->it + i];
                if (HK(u) == 1 && (!u->u.pe || !kh1_vu1_grid_pinned(u->u.pe, items[c->it + i].pgen))) {
                    c->pok = 0;
                    return 0;
                }
            }
            c->pok = 1;
            c->pdrops = drops;
            cell_box(c);
            return 0;
        }
        e[k++] = h->u.pe;
    }
    c->pok = 1;
    c->pdrops = drops;
    cell_box(c);
    return 1;
}
extern int kh1_vu1_grid_rdy;     /* vu1.c: the chain's kind while its state stands (kh1_vu1_grid_unready: -1) */
extern u32 kh1_vu1_rows_ver;     /* moved each time grid_ready works it out */
int kh1_natgrid_replay(const u32 *data, u32 qwc, const KH1NatGridOut *o, u32 *cl, u32 *wl, u32 *nb, u32 *nd) {
    const void *e[NG_BATCHES], *e2[NG_BATCHES];
    static u32 key[5], ver, fr; /* 2026-12-31: a chain's: asked once while its state stands, not a cell at a time */
    static int quiet;
    int same;
    NgCell *c;
    u32 i, k, t0 = 0, t1 = 0;
    int pinned, timed, hold;
    static u32 tick;
    if (!kh1_natgrid || !(c = find(data, qwc))) return 0;
    timed = kh1_vu1_clock && !(tick++ & 3);
    if (timed) t0 = kh1_vu1_clock();
    if (c->kind != (u8)kh1_vu1_grid_kind) return 0; /* (0.0.52: recorded on another chain) */
    { /* 0.0.62 (natgridhash): the hash one frame in N while the game loads nothing */
        const u32 N = (u32)kh1_natgrid_hashn, turn = (u32)(c - cells);
        same = kh1_vu1_grid_once && kh1_vu1_grid_rdy == c->kind && ver == kh1_vu1_rows_ver;
        if (!same) {
            fr = (u32)kh1_host_frame();
            quiet = ng_quiet(fr);
        }
        if (kh1_natgrid_hashn <= 1 || !c->hok || quiet || (N & (N - 1) ? (fr + turn) % N : (fr + turn) & (N - 1)) == 0) {
            if (c->hash != hash_of(data, qwc)) {
                kh1_natgrid_changed++;
                c->hok = 0;
                cm_epoch++; /* (natgridmemo: no kept list names it as it was) */
                return 0;
            }
            c->hok = 1;
            kh1_natgrid_hashdone++;
        } else
            kh1_natgrid_hashskip++;
    }
    if (!same) {
        if (!kh1_vu1_grid_ready()) {
            kh1_natgrid_notready++;
            return 0;
        }
        kh1_vu1_grid_key(key);
        ver = kh1_vu1_rows_ver;
    }
    pinned = kh1_natgrid_pin && replay_pinned(c, data, key, e);
    if (pinned) kh1_natgrid_pinhits++; /* (check mode too: the pinned answers it compares) */
    if (!pinned || kh1_natgrid_pin == 2) {
        if (!replay_find(c, data, e2)) { /* (its pins stay: a P3 batch outside the view now may be back next frame) */
            if (pinned) kh1_natgrid_pinbad++; /* (check mode: the pinned answer would have replayed it) */
            return 0;
        }
        for (i = k = 0; i < c->nit; i++)
            if (HK(&hot[c->it + i]) == 1) {
                if (pinned && e[k] != e2[k]) kh1_natgrid_pinbad++;
                e[k] = e2[k];
                k++;
            }
        if (kh1_natgrid_pin && !pinned) { /* the lookups' answers kept for the next time */
            for (i = k = 0; i < c->nit; i++) {
                NgHot *h = &hot[c->it + i];
                if (HK(h) != 1) continue;
                h->u.pe = e[k];
                items[c->it + i].pgen = kh1_vu1_grid_gen(e[k]);
                k++;
            }
            memcpy(c->key, key, sizeof c->key);
            c->pinned = 1;
            c->pok = 0; /* (0.0.63: the next replay checks them once before they are trusted) */
            kh1_natgrid_pinmade++;
            cm_epoch++;
        }
    }
    if (timed) {
        t1 = kh1_vu1_clock();
        kh1_natgrid_us[0] += t1 - t0;
    }
    hold = kh1_natgrid >= 2 && kh1_natgrid_sort && (!c->kind || (c->kind == 1 && kh1_natgrid_sort2 && cell_solid(c)) || (c->kind == 2 && p3_on()));
    if (c->kind == 1) kh1_natgrid_sort2_n[!hold]++;
    if ((sp_nb || sp_nd) && (!hold || sp_kind != c->kind)) kh1_natgrid_flush();
    else if (hold && m_n) m_flush();
    if (hold) sp_kind = c->kind;
    if (kh1_natgrid >= 2 && kh1_natgrid_merge && c->kind && !hold) { /* 0.0.59: P2 / P3 joined to the run before when they can */
        int joined = 0;
        if (m_n && m_kind != c->kind) m_flush();
        for (i = k = 0; i < c->nit; i++) {
            const NgHot *t = &hot[c->it + i];
            if (HK(t) == 2) continue;
            if (!HK(t)) {
                const u32 *q = qws[t->u.off], tn = HN(t);
                if (m_dq && m_kind == c->kind && m_dn == tn && kh1_bytes_same(m_dq, q, tn * 16)) {
                    kh1_natgrid_mdirects++; /* (the GS state is these words already: the run goes on) */
                    continue;
                }
                m_flush();
                o->direct(o->ctx, q, tn);
                m_dq = q;
                m_dn = tn;
                m_kind = c->kind;
                continue;
            }
            if (m_n == M_MAX) m_flush();
            if (!k && m_n) joined = 1; /* (the cell's first batch after an earlier cell's: one payload for both) */
            if (!m_n) {
                m_o = *o;
                m_kind = c->kind;
            }
            m_e[m_n] = e[k++];
            m_tw[m_n++] = t->b;
        }
        kh1_natgrid_mcells += joined;
    } else
    if (hold) { /* 0.0.44: held, to be handed on grouped (kh1_natgrid_flush; P0's opaque cells, and P2's without blending) */
        m_dq = 0; /* (the flush leaves another texture packet than the run before it had) */
        u32 nd2 = 0, nb2 = 0;
        for (i = 0; i < c->nit; i++) nd2 += HK(&hot[c->it + i]) == 0, nb2 += HK(&hot[c->it + i]) == 1;
        if (sp_nb + nb2 > (c->kind == 2 ? P3_B : SP_B) || sp_nd + nd2 > SP_D) kh1_natgrid_flush();
        sp_o = *o;
        for (i = k = 0; i < c->nit; i++) {
            const NgHot *t = &hot[c->it + i];
            if (HK(t) == 0) sp_direct(qws[t->u.off], HN(t));
            else if (HK(t) == 1) {
                sp_b[sp_nb].e = e[k++];
                sp_b[sp_nb].tw = t->b;
                if (c->kind == 2) p3_hold(sp_nb);
                sp_b[sp_nb++].d = sp_cur;
            }
        }
        if (cm_on) cm_cell(c, data, qwc, pinned, key);
    } else
    for (i = k = 0; i < c->nit;) {
        const NgHot *t = &hot[c->it + i];
        u32 n, tw[NG_BATCHES];
        if (HK(t) == 2) {
            i++;
            continue;
        }
        if (!HK(t)) {
            o->direct(o->ctx, qws[t->u.off], HN(t));
            i++;
            continue;
        }
        if (kh1_natgrid < 2) {
            o->path1(o->ctx, 1);
            kh1_vu1_grid_draw(e[k++], t->b);
            i++;
            continue;
        }
        for (n = 0; i < c->nit && HK(&hot[c->it + i]) == 1; i++, n++) tw[n] = hot[c->it + i].b; /* the run */
        o->path1(o->ctx, n);
        kh1_vu1_grid_draw_run(e + k, tw, n);
        k += n;
        kh1_natgrid_runs++;
    }
    if (timed) kh1_natgrid_us[1] += kh1_vu1_clock() - t1;
    kh1_vif1_code(0x01000000u | (u32)c->wl << 8 | c->cl); /* STCYCL as the cell's words leave it */
    *cl = c->cl;
    *wl = c->wl;
    *nb = c->nb;
    *nd = c->nd;
    kh1_natgrid_replayed++;
    kh1_natgrid_kind_n[c->kind % 3][0]++;
    kh1_natgrid_kind_n[c->kind % 3][1] += c->nit;
    kh1_natgrid_rbatches += c->nb;
    return 1;
}

/* recording */
static int rec_on, rec_bad;
static const u32 *rec_data;
static u32 rec_qwc, rec_it, rec_q, rec_nb, rec_nd;

int kh1_natgrid_rec_begin(const u32 *data, u32 qwc) {
    kh1_natgrid_walked++;
    rec_on = 0;
    if (!kh1_natgrid || !qwc || !kh1_vu1_grid_ready()) return 0;
    if (nitem + 2 * NG_BATCHES > NG_ITEMS || nqw + qwc > NG_QW || ncell >= NG_SLOTS * 3 / 4) kh1_natgrid_reset();
    rec_on = 1;
    rec_bad = 0;
    rec_data = data;
    rec_qwc = qwc;
    rec_it = nitem;
    rec_q = nqw;
    rec_nb = rec_nd = 0;
    kh1_vu1_grid_rec = 1;
    return 1;
}

void kh1_natgrid_rec_code(u32 cmd) {
    if (!rec_on) return;
    switch (cmd) {
    case 0x00: case 0x01: case 0x10: case 0x11: case 0x13: /* NOP, STCYCL, FLUSHE / FLUSH / FLUSHA */
        return;
    case 0x17: /* MSCNT: the run says whether it was a natvbmap hit */
        kh1_vu1_grid_hit = 0;
        return;
    case 0x50: case 0x51:
        rec_nd++;
        return;
    }
    if ((cmd & 0x60) == 0x60 && !(cmd & 0x10)) return; /* UNPACK, not masked */
    rec_bad = 1; /* a code whose effect a replay does not make (MSCAL, BASE / OFFSET, MPG, STMASK / STROW ...) */
}

void kh1_natgrid_rec_mscnt(void) {
    NgItem *t;
    u32 k;
    if (!rec_on || rec_bad) return;
    if (!kh1_vu1_grid_hit || rec_nb >= NG_BATCHES - 1 || nitem >= NG_ITEMS) {
        rec_bad = 1;
        return;
    }
    hot[nitem].k = HKN(1, 0);
    hot[nitem].b = kh1_vu1_grid_tw;
    hot[nitem].u.pe = 0; /* (0.0.51: pinned at its cell's first replay) */
    t = &items[nitem++];
    for (k = 0; k < 4; k++) t->w[k] = kh1_vu1_grid_w[k];
    t->nv = kh1_vu1_grid_nv;
    t->fmt = kh1_vu1_grid_fmt;
    t->pgen = 0;
    rec_nb++;
}

/* 0.0.32: a DIRECT's data words, where they are in the cell (n words at src), before its qwords are handed on */
void kh1_natgrid_rec_direct_src(const u32 *src, u32 n) {
    NgHot *t;
    if (!rec_on || rec_bad) return;
    if (src < rec_data || (u32)(src - rec_data) + n > rec_qwc * 4 || nitem >= NG_ITEMS || (n & 3)) {
        rec_bad = 1;
        return;
    }
    t = &hot[nitem++];
    t->k = HKN(2, n);
    t->u.off = (u32)(src - rec_data);
    t->b = nqw; /* its qwords are copied from here on */
}

void kh1_natgrid_rec_direct(const u32 *q, u32 n) {
    NgHot *t;
    if (!rec_on || rec_bad || !n) return;
    if (nitem >= NG_ITEMS || nqw + n > NG_QW) {
        rec_bad = 1;
        return;
    }
    t = &hot[nitem++];
    t->k = HKN(0, n);
    t->u.off = nqw;
    memcpy(qws[nqw], q, n * 16);
    nqw += n;
}

void kh1_natgrid_rec_end(int clean, u32 cl, u32 wl) {
    u32 s, k;
    NgCell *c;
    kh1_vu1_grid_rec = 0;
    if (!rec_on) return;
    rec_on = 0;
    if (!clean || rec_bad || !rec_nb || cl > 255 || wl > 255) {
        kh1_natgrid_unkept++;
        nitem = rec_it; /* what it put is not kept */
        nqw = rec_q;
        return;
    }
    if (!(c = find(rec_data, rec_qwc))) { /* a new slot (a kept one whose words changed is written over) */
        s = slot_of(rec_data);
        for (k = 0; k < NG_PROBE; k++) {
            c = &cells[(s + k) & (NG_SLOTS - 1)];
            if (!c->data) break;
        }
        if (k == NG_PROBE) { /* a full run of slots: forget the run's first */
            c = &cells[s];
            ncell--;
        }
        ncell++;
    }
    c->data = rec_data;
    c->qwc = rec_qwc;
    c->hash = hash_of(rec_data, rec_qwc);
    c->it = rec_it;
    c->nit = nitem - rec_it;
    c->cl = (u8)cl;
    c->wl = (u8)wl;
    c->nb = (u8)rec_nb;
    c->nd = (u8)(rec_nd > 255 ? 255 : rec_nd);
    c->pinned = 0;
    c->pok = 0;
    c->hok = 0; /* (0.0.62: hashed every frame until a replay finds its words as recorded) */
    c->kind = (u8)kh1_vu1_grid_kind;
    c->solid = 0;
    kh1_natgrid_recorded++;
    cm_epoch++; /* (natgridmemo: a kept list naming this slot's cell as it was is stale) */
}
/* 2026-12-31: a far mesh's block (dmawalk.c ra_send, the P2 objects; End of the World's rocks: 250 batches a picture read word by word) handed on from its steps, in
 * the game's order, one payload a batch as nd_23's hits make them.  It rests on what a cell's replay rests on: the P2 state by grid_ready and grid_key, the entries by
 * pointer while none left the lookup, each in front of the near plane; its words sampled one picture in natgridhash's N, its batches' words whole in turn.  While
 * anything loads it is walked, and after a load it is recorded anew.  A DIRECT is handed on from the game's own words, as the walk does */
#define FB_BLOCKS 64u
#define FB_STEPS 4096u
typedef struct { u32 n, at; const void *e; u32 nv, fmt; const u32 *w[4]; } FbStep; /* n: a DIRECT's qwords, from the block's word at; 0 a batch, at its tw */
typedef struct { const u32 *data; u32 qwc, hash, it, nit, seen, stamp, drops, key[5]; f32 box[6]; u8 cl, wl, have, pinned; } FbBlock;
static FbBlock fb[FB_BLOCKS], *fb_cur;
static FbStep *fb_s;
static u32 fb_n, fb_used;
static int fb_bad, fb_open;
int kh1_natgrid_far = 1, kh1_natgrid_far_rec; /* env KH1_HOST_NATGRIDFAR: 0 walks every block */
u32 kh1_natgrid_far_n[3]; /* blocks handed on, their batches, blocks recorded */
static FbStep *fb_put(void) {
    if (fb_used == FB_STEPS) return 0;
    fb_cur->nit++;
    return &fb_s[fb_used++];
}
int kh1_natgrid_far_replay(const u32 *data, u32 qwc, void *ctx, void (*direct)(void *, const u32 *, u32), void (*path1)(void *, u32), u32 *cl, u32 *wl) {
    extern void *malloc(__SIZE_TYPE__);
    extern char *getenv(const char *);
    extern int atoi(const char *);
    static int asked;
    const u32 fr = (u32)kh1_host_frame(), N = kh1_natgrid_hashn > 1 ? (u32)kh1_natgrid_hashn : 1u;
    const int was = kh1_vu1_grid_kind;
    u32 key[5], i, j, k;
    FbBlock *b = 0;
    FbStep *s;
    int ok = 0, clear;
    if (!asked) {
        const char *v = getenv("KH1_HOST_NATGRIDFAR");
        asked = 1;
        if (v) kh1_natgrid_far = atoi(v);
    }
    kh1_natgrid_far_rec = 0;
    if (!kh1_natgrid_far || kh1_natgrid != 2 || kh1_natgrid_pin != 1 || !kh1_vu1_grid_clear || ng_quiet(fr)) return 0;
    if (!fb_s && !(fb_s = (FbStep *)malloc(FB_STEPS * sizeof *fb_s))) { kh1_natgrid_far = 0; return 0; }
    for (i = 0; i < fb_n; i++)
        if (fb[i].data == data && fb[i].qwc == qwc) { b = &fb[i]; break; }
    if (!b) {
        if (fb_n == FB_BLOCKS) fb_n = fb_used = 0;
        b = &fb[fb_n++];
        memset(b, 0, sizeof *b);
        b->data = data;
        b->qwc = qwc;
        b->stamp = ng_stamp_was;
    }
    if (b->stamp != ng_stamp_was) { b->stamp = ng_stamp_was; b->have = 0; b->seen = 0; } /* (something was loaded since) */
    if (!b->have) {
        if ((b->seen++ & 63) != 3) return 0; /* (from the fourth time: its batches have their entries by then) */
        if (fb_used + 1024 > FB_STEPS) { fb_n = fb_used = 0; return 0; }
        b->it = fb_used;
        b->nit = 0;
        b->pinned = 0;
        fb_cur = b;
        fb_bad = fb_open = 0;
        kh1_natgrid_far_rec = 1;
        kh1_vu1_grid_rec = 1;
        return 0;
    }
    kh1_vu1_grid_kind = 1;
    kh1_vu1_grid_unready();
    if (!kh1_vu1_grid_ready()) goto out;
    kh1_vu1_grid_key(key);
    s = fb_s + b->it;
    if (!b->pinned || b->drops != kh1_natvb_map_drops || memcmp(key, b->key, sizeof key)) {
        b->pinned = 0;
        for (i = k = 0; i < b->nit; i++) {
            const f32 *x;
            if (s[i].n) continue;
            if (!(s[i].e = kh1_vu1_grid_find((const u32 *const *)s[i].w, s[i].nv, s[i].fmt)) || !kh1_vu1_grid_same(s[i].e)) goto out;
            x = kh1_natvb3_box_of((const KH1NatVb *)s[i].e);
            for (j = 0; j < 3; j++) {
                if (!k || x[j] < b->box[j]) b->box[j] = x[j];
                if (!k || x[3 + j] > b->box[3 + j]) b->box[3 + j] = x[3 + j];
            }
            k++;
        }
        memcpy(b->key, key, sizeof b->key);
        b->drops = kh1_natvb_map_drops;
        b->pinned = 1;
    }
    if ((fr + (u32)(b - fb)) % N == 0 && b->hash != hash_of(data, qwc)) { b->have = 0; b->seen = 0; goto out; }
    for (i = fr % N; i < b->nit; i += N)
        if (!s[i].n && !kh1_vu1_grid_same(s[i].e)) { b->pinned = 0; goto out; }
    clear = kh1_vu1_grid_clear(b->box);
    if (!clear)
        for (i = 0; i < b->nit; i++)
            if (!s[i].n && !kh1_vu1_grid_visible(s[i].e, s[i].w[1], s[i].nv)) goto out;
    for (i = 0; i < b->nit; i++) {
        if (s[i].n) direct(ctx, data + s[i].at, s[i].n);
        else {
            path1(ctx, 1);
            kh1_vu1_grid_draw_run(&s[i].e, &s[i].at, 1);
            kh1_natgrid_far_n[1]++;
        }
    }
    if (kh1_natgrid_far_n[0]++ % 2000 == 0) printf("kh1-far: %u far blocks handed on from their steps, %u batches; recorded %u\n", kh1_natgrid_far_n[0], kh1_natgrid_far_n[1], kh1_natgrid_far_n[2]);
    *cl = b->cl;
    *wl = b->wl;
    ok = 1;
out:
    kh1_vu1_grid_unready();
    kh1_vu1_grid_kind = was;
    return ok;
}
/* the walk's words while a block is recorded: a code before it goes to VIF1; a MSCNT after its run */
void kh1_natgrid_far_code(u32 cmd, const u32 *next, u32 imm) {
    FbStep *s;
    switch (cmd) {
    case 0x00: case 0x01: case 0x10: case 0x11: case 0x13: return; /* NOP, STCYCL, FLUSHE / FLUSH / FLUSHA */
    case 0x17: kh1_vu1_grid_hit = 0; return;
    case 0x50: case 0x51:
        if (fb_bad || !imm || next < fb_cur->data || (u32)(next - fb_cur->data) + imm * 4 > fb_cur->qwc * 4 || !(s = fb_put())) { fb_bad = 1; return; }
        s->n = imm;
        s->at = (u32)(next - fb_cur->data);
        return;
    }
    if ((cmd & 0x60) == 0x60 && !(cmd & 0x10)) { fb_open = 1; return; } /* UNPACK, not masked */
    fb_bad = 1;
}
void kh1_natgrid_far_mscnt(void) {
    FbStep *s;
    u32 k;
    /* (unsigned colours only: under a colour scale grid_ready's rows tint every batch, nd_23 only those) */
    if (fb_bad || !kh1_vu1_grid_hit || !(kh1_vu1_grid_fmt & 1) || !(s = fb_put())) { fb_bad = 1; return; }
    s->n = 0;
    s->at = kh1_vu1_grid_tw;
    s->e = 0;
    s->nv = kh1_vu1_grid_nv;
    s->fmt = kh1_vu1_grid_fmt;
    for (k = 0; k < 4; k++) s->w[k] = kh1_vu1_grid_w[k];
    fb_open = 0;
}
void kh1_natgrid_far_end(int clean, u32 cl, u32 wl) {
    FbBlock *b = fb_cur;
    kh1_natgrid_far_rec = 0;
    kh1_vu1_grid_rec = 0;
    if (!clean || fb_bad || fb_open || !b->nit || cl > 255 || wl > 255) { fb_used = b->it; return; }
    b->hash = hash_of(b->data, b->qwc);
    b->cl = (u8)cl;
    b->wl = (u8)wl;
    b->have = 1;
    kh1_natgrid_far_n[2]++;
}
