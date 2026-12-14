#ifndef F5_DESKTOP_H
#define F5_DESKTOP_H
#include "protocol.h"

typedef struct {
    u8 mouse, mods, key[3], consumer;
    SystemKeys system;
} Desktop;

STATIC_ASSERT(desktop_size, sizeof(Desktop) == 8);

extern u8 desktop_active;
extern const u8 masks[4], diff_masks[4];

int desktop_empty(const Desktop *s);
void clear_desktop(Desktop *s);
void clear_extra(FullInput *p, u8 *last);
void merge_desktop(u8 groups, const FullInput *p, u8 high, Desktop *held_state);
u8 stage_desktop(const Desktop *s, const Desktop *sent, FullInput *p, u8 *pending);
void record_desktop(u8 index, const FullInput *p, Desktop *s);

#endif
