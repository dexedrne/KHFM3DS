#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Only the standard, unrelocated field mesh. Preserve Sora's skeleton, face,
// shadow and animation data, including any changes already made by the game.
static inline int kh_coat(uint8_t *model, const uint8_t *costume, size_t length) {
    if (!costume || length != 0x83f00 || memcmp(model,costume,0x50) ||
        memcmp(model+0xd0,costume+0xd0,16)) return 0;
    memcpy(model+0x50,costume+0x50,0x80);
    memcpy(model+0x38e0,costume+0x38e0,0x50bd0-0x38e0);
    memcpy(model+0x72300,costume+0x72300,16384);
    memcpy(model+0x82f00,costume+0x82f00,1024);
    return 1;
}
