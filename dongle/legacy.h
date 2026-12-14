#ifndef RECEIVER_LEGACY_H
#define RECEIVER_LEGACY_H

#include "platform.h"
#include <stddef.h>

typedef struct {
    u8 reset_prefix[4], extra04[4];
    u16 lx, ly, rx, ry;
    u8 extra16[4], reserved20[8], extra28[3];
    u8 reset_bytes[2];
    u16 reset_word;
    u8 reserved35;
    u8 lt, rt, extra38[2], buttons_lo, buttons_hi;
    u8 reserved42[2];
    u8 mode, reset_tail[12];
} LegacyInput;
STATIC_ASSERT(legacy_layout, sizeof(LegacyInput) == 57 && offsetof(LegacyInput, mode) == 44);

#endif
