#pragma once
#include <stdio.h>

/* One atomic snapshot from the command thread to the display thread. */
extern unsigned kh1_action_meter;

static inline unsigned kh1_action_label(char *text, unsigned size) {
    unsigned meter = __atomic_load_n(&kh1_action_meter, __ATOMIC_RELAXED);
    unsigned kind = (meter >> 8) & 3, count = meter & 255;
    if (!meter) text[0] = 0;
    else if (!kind) snprintf(text, size, "DRIVE %u/3", count);
    else snprintf(text, size, "%s %us %u%s", kind == 1 ? "SHADOW" : "LIGHT",
                  count, (meter >> 10) & 3, meter & 4096 ? " +" : "");
    return meter;
}
