#ifndef F5_LEGACY_H
#define F5_LEGACY_H

#include "platform.h"
#include <stddef.h>

/* Only the fields touched by the stock setup routine are reset. */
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
    /* In both images the USB output buffer begins 84 bytes after the
     * input state. No owner is known for the last 27 bytes. */
    u8 reserved57[27];
} LegacyInput;
STATIC_ASSERT(legacy_layout, sizeof(LegacyInput) == 84 && offsetof(LegacyInput, mode) == 44);
STATIC_ASSERT(state_buttons, offsetof(LegacyInput, buttons_lo) == 40);
STATIC_ASSERT(state_tail, offsetof(LegacyInput, reset_tail) == 45 && offsetof(LegacyInput, reserved57) == 57);

static inline void reset_legacy_input(LegacyInput *s, u8 mode)
{
    if (mode == 1)
        s->mode = 3;
    else if (!mode)
        s->mode = 0xa5;
    s->lx = 128;
    s->ly = 128;
    s->rx = 128;
    s->ry = 128;
    for (size_t i = 0; i < sizeof s->reset_prefix; i++)
        s->reset_prefix[i] = 0;
    s->lt = 0;
    s->rt = 0;
    for (size_t i = 0; i < sizeof s->reset_bytes; i++)
        s->reset_bytes[i] = 0;
    s->reset_word = 0;
    for (size_t i = 0; i < sizeof s->reset_tail; i++)
        s->reset_tail[i] = 0;
}

#endif
