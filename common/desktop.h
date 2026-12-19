#ifndef F5_DESKTOP_H
#define F5_DESKTOP_H
#include "protocol.h"

/* The scheduler uses zero-based slots. The radio uses group bits and USB uses report IDs. */
enum { SLOT_MOUSE, SLOT_KEYBOARD, SLOT_CONSUMER, SLOT_SYSTEM, DESKTOP_SLOTS };

typedef struct {
    u8 mouse, mods, key[3], consumer;
    SystemKeys system;
} Desktop;

STATIC_ASSERT(desktop_size, sizeof(Desktop) == 8);

/* Held keys and buttons are released when the controller stops reporting them. */
enum { DESKTOP_RELEASE_US = 200 * 1000 };
extern Desktop desktop_held, desktop_reported;
extern FullInput desktop_input;
extern u32 last_desktop_tick;
extern u8 desktop_dirty_mask, next_desktop;
extern s8 wheel;

#define DESKTOP_GROUPS {MOUSE, KEYBOARD, CONSUMER, SYSTEM}
extern const u8 group_masks[DESKTOP_SLOTS];

int group_equal(u8 group, const Desktop *a, const Desktop *b);
u8 matched_groups(u8 mask, const Desktop *s, const FullInput *p);
int desktop_empty(const Desktop *s);
void clear_desktop(Desktop *s);
void clear_extra(FullInput *p);
void merge_desktop(u8 groups, const FullInput *p, u8 high, Desktop *held_state);
u8 stage_desktop(const Desktop *s, const Desktop *sent, FullInput *p, u8 *pending);
void record_desktop(u8 index, const FullInput *p, Desktop *s);

#endif
