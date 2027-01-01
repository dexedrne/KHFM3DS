#ifndef KH1_N3DS_KF3_H
#define KH1_N3DS_KF3_H
/* One draw as tools/n3ds/framedump.c writes it and host/n3ds/gpu.c draws it: the port's own state (drawstate.h's
 * KH1PipeKey and KH1DrawUniforms, sampler.h's axes), byte for byte, without its headers.  framedump.c checks the size. */
#include <stdint.h>

typedef struct {
    uint8_t tex, texa, tfx, tcc, fst, fog, pre_a, pre_d, pre_floor, csel, fetch, discard, atst, su, sv, setup, datm, fabcd, fpsm, fbm[4], lin, fast;
} Kf3Shader;
typedef struct { uint8_t cls, blend, eq, fs, fd, mask, ztest, zwrite, stencil; Kf3Shader sh; } Kf3Pipe;
typedef struct { uint32_t aref, fix, fogcol, ta0, aem, ta1, u0, u1, v0, v1, abcd, psm, fbmsk; } Kf3Uni;
typedef struct {
    int32_t tex;                       /* a texture's number, -1 none */
    uint8_t src, tw, th, pad0;         /* 1 + the target it samples instead; the size its coordinates are over, as powers of 2 */
    uint8_t addr_u, addr_v, linear, wtex;
    uint8_t shade_u, shade_v, cls, stencil;
    uint16_t ulo, uhi, vlo, vhi;
    int16_t sx0, sy0, sx1, sy1;
    Kf3Pipe pipe;
    uint8_t pad[(4 - sizeof(Kf3Pipe) % 4) % 4];
    Kf3Uni u;
    uint32_t vert, cull, nmat, nv, stride;
} Kf3Draw;
_Static_assert(sizeof(Kf3Draw) == 140, "framedump.c's DrawHead");

enum { KF3_VERT_MAP = 35, KF3_VERT_PPP = 49 /* an effect's mesh */ }; /* vertex.h KH1_VERT_MAP: from here 7 forms of the map's foggy pieces */
enum { KF3_RT_DISPLAY, KF3_RT_ZCOLOR, KF3_RT_MOVIE, KF3_RT_MAIN, KF3_RT_SLOT, KF3_RT_OFFSCREEN, KF3_RT_CLUT, KF3_RT_OTHER };
#endif
