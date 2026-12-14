/* Keyboard, mouse, consumer and system reports. */
#include <string.h>
#include "app.h"
#include "io_stats.h"

#ifdef F5_CONTROLLER
Desktop desktop_held = {.mouse = 0};
u8 next_desktop = SLOT_MOUSE;
s8 wheel = 0;

Queue short_queue = QUEUE_INIT(short_command_packets);
ReportBuffer report_buffer = {.frame.report.bytes = {SYNC_FIRST, SYNC_SECOND, CMD_INPUT}};
u8 axis_mode = 2;
const u8 group_masks[DESKTOP_SLOTS] = DESKTOP_GROUPS;

/* The controller has additional unassigned RAM around the shared counter. */
u8 reserved_after_stats[76];
u8 reserved_before_report_cache[8];
#endif

u16 window_events;
Desktop desktop_reported = {.mouse = 0};

int group_empty(u8 group, const Desktop *s)
{
    if (!s)
        return 1;
    switch (group) {
        case MOUSE:
            return !s->mouse;
        case KEYBOARD:
            return !s->mods && !s->key[0] && !s->key[1] && !s->key[2];
        case CONSUMER:
            return !s->consumer;
        case SYSTEM:
            return !s->system.bits;
        default:
            return 1;
    }
}

int desktop_empty(const Desktop *s)
{
    return group_empty(MOUSE, s) && group_empty(KEYBOARD, s) && group_empty(CONSUMER, s) &&
           group_empty(SYSTEM, s);
}

int input_empty(u8 group, const FullInput *s, u8 high)
{
    switch (group) {
        case MOUSE:
            return !s->mouse;
        case KEYBOARD:
            return !s->mods && !s->key[0] && !s->key[1] && !s->key[2];
        case CONSUMER:
            return !s->consumer;
        case SYSTEM: {
            u16 sys = s->system.bits;
            ((u8 *)&sys)[1] = high;
            return !sys;
        }
        default:
            return 1;
    }
}

int group_equal(u8 group, const Desktop *a, const Desktop *b)
{
    switch (group) {
        case MOUSE:
            return a->mouse == b->mouse;
        case KEYBOARD:
            return a->mods == b->mods && a->key[0] == b->key[0] && a->key[1] == b->key[1] &&
                   a->key[2] == b->key[2];
        case CONSUMER:
            return a->consumer == b->consumer;
        case SYSTEM:
            return a->system.bits == b->system.bits;
        default:
            return 1;
    }
}

void merge_desktop(u8 groups, const FullInput *p, u8 high, Desktop *held_state)
{
    if (groups & MOUSE) {
        if (input_empty(MOUSE, p, high))
            held_state->mouse = 0;
        else
            held_state->mouse = p->mouse;
    }
    if (groups & KEYBOARD) {
        if (input_empty(KEYBOARD, p, high)) {
            held_state->mods = 0;
            for (size_t i = 0; i < sizeof held_state->key; i++)
                held_state->key[i] = 0;
        } else {
            held_state->mods = p->mods;
            for (size_t i = 0; i < sizeof held_state->key; i++)
                held_state->key[i] = p->key[i];
        }
    }
    if (groups & CONSUMER) {
        if (input_empty(CONSUMER, p, high))
            held_state->consumer = 0;
        else
            held_state->consumer = p->consumer;
    }
    if (groups & SYSTEM) {
        if (input_empty(SYSTEM, p, high))
            held_state->system.bits = 0;
        else {
            held_state->system.low = p->system.low;
            held_state->system.high = high;
        }
    }
}

void clear_desktop(Desktop *s)
{
    memset(s, 0, sizeof *s);
}

void clear_extra(FullInput *p, u8 *last)
{
    memset(&p->mouse, 0, sizeof(*p) - offsetof(FullInput, mouse));
    if (last)
        *last = 0;
}

static const u8 stage_masks[DESKTOP_SLOTS] = DESKTOP_GROUPS;

u8 stage_desktop(const Desktop *s, const Desktop *sent, FullInput *p, u8 *pending)
{
    u8 changed = 0;
    for (int i = 0; i < DESKTOP_SLOTS; i++) {
        u8 group = stage_masks[i];
        if (group_equal(group, s, sent))
            continue;
        changed |= group;
        switch (group) {
            case MOUSE:
                p->mouse = s->mouse;
                p->dx = 0;
                p->dy = 0;
                break;
            case KEYBOARD:
                p->mods = s->mods;
                for (size_t key = 0; key < sizeof p->key; key++)
                    p->key[key] = s->key[key];
                break;
            case CONSUMER:
                p->consumer = s->consumer;
                break;
            case SYSTEM:
                p->system.bits = s->system.bits;
                break;
        }
    }
    if (pending)
        *pending |= changed;
    return changed;
}

void record_desktop(u8 index, const FullInput *p, Desktop *s)
{
    switch (index) {
        case SLOT_MOUSE:
            s->mouse = p->mouse;
            break;
        case SLOT_KEYBOARD:
            s->mods = p->mods;
            for (size_t i = 0; i < sizeof s->key; i++)
                s->key[i] = p->key[i];
            break;
        case SLOT_CONSUMER:
            s->consumer = p->consumer;
            break;
        case SLOT_SYSTEM:
            s->system.bits = p->system.bits;
            break;
    }
}

u8 matched_groups(u8 mask, const Desktop *s, const FullInput *p)
{
    static const u8 groups[DESKTOP_SLOTS] = DESKTOP_GROUPS;
    u8 equal = 0;
    if (mask && s && p) {
        Desktop current;
        current.mouse = p->mouse;
        current.mods = p->mods;
        for (size_t i = 0; i < sizeof current.key; i++)
            current.key[i] = p->key[i];
        current.consumer = p->consumer;
        current.system.bits = p->system.bits;
        for (int i = 0; i < DESKTOP_SLOTS; ++i)
            if ((mask & groups[i]) && group_equal(groups[i], s, &current))
                equal |= groups[i];
    }
    return equal;
}
