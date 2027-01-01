/* The pictures of the game made into the chip's textures (texmake.c): what gpu.c's long way makes, bit for bit, in a fifth of the time.
 * Plain C, no library's types, so that tools/n3ds/texmake_test.c compares the two on a computer. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { TM_RGBA8, TM_5551, TM_565 }; /* the chip's forms */
typedef struct {
    unsigned w, h;            /* the texture's, powers of 2 from 8 on */
    const uint16_t *cx;       /* each column's in the picture, */
    const uint8_t *const *ry; /* and each row's first byte */
} TmShape;
/* which palette entries the n bytes of an indexed picture name, a bit each (p4: two a byte) */
void tm_has(const uint8_t *px, unsigned n, bool p4, uint32_t has[8]);
/* an indexed picture, its sizes 0 .. levels - 1 one after another at out.  lut: its colours, RGBA8, 0xFF the solid alpha; form TM_565: every one it
 * names is solid.  work: w * h / 4 words */
void tm_indexed(const TmShape *s, bool p4, const uint32_t *lut, int form, unsigned levels, void *out, uint32_t *work);
/* one with its colours in it, RGBA8 or (short) A1B5G5R5, into work (w * h words, in the chip's order).  alpha: the PS2's for all its texels, 0 their own
 * (short ones: for those without their bit); raw: the alphas as they are.  The answer's bits: 1 all solid, 2 every alpha 0 or 255, 4 one over 0x80 */
unsigned tm_read(const TmShape *s, bool is_short, uint32_t alpha, bool raw, uint32_t *work);
/* and from there into the chip's form, every size; work is spent */
void tm_words(unsigned w, unsigned h, int form, unsigned levels, void *out, uint32_t *work);
