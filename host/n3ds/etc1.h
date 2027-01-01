#pragma once
#include <stdbool.h>
#include <stdint.h>
/* n blocks of 16 texels, RGBA8 in the chip's order, into ETC1A4: 16 bytes each */
void etc1a4_blocks(const uint32_t *src, unsigned n, void *dst);
/* one block's squared errors against its texels, as the chip shows it: colour (three channels, by what of it shows) and alpha */
void etc1a4_error(const uint32_t *src, const void *block, uint32_t *colour, uint32_t *alpha);
