#include "receiver.h"
#include "scheduler.h"

int group_equal(u8 group, const Desktop *a, const Desktop *b) __attribute__((pure));
u8 matched_groups(u8 mask, const Desktop *s, const FullInput *p)
{
    u8 equal = 0;
    if (mask && s && p) {
        Desktop current;
        current.mouse = p->mouse;
        current.mods = p->mods;
        current.key[0] = p->key[0];
        current.key[1] = p->key[1];
        current.key[2] = p->key[2];
        current.consumer = p->consumer;
        current.system.bits = p->system.bits;
        for (int i = 0; i < DESKTOP_SLOTS; ++i)
            if ((mask & diff_masks[i]) && group_equal(diff_masks[i], s, &current))
                equal |= diff_masks[i];
    }
    return equal;
}

u16 events;
