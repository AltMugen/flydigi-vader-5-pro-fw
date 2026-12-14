/* Keyboard, mouse, consumer and system reports. */
#include <string.h>
#include "app.h"

Desktop desktop_held = {.mouse = 0};
u8 next_desktop = 0;
s8 wheel = 0;
Desktop desktop_reported = {.mouse = 0};

Queue short_queue = QUEUE_INIT(short_command_packets);
ReportBuffer report_buffer = {.bytes = {0, SYNC_FIRST, SYNC_SECOND, CMD_INPUT}};
u8 axis_mode = 2;
const u8 masks[4] = {MOUSE, KEYBOARD, CONSUMER, SYSTEM};
const u8 diff_masks[4] = {MOUSE, KEYBOARD, CONSUMER, SYSTEM};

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
            return !s->system;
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
            u16 sys = s->system;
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
            return a->system == b->system;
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
            held_state->key[0] = 0;
            held_state->key[1] = 0;
            held_state->key[2] = 0;
        } else {
            held_state->mods = p->mods;
            held_state->key[0] = p->key[0];
            held_state->key[1] = p->key[1];
            held_state->key[2] = p->key[2];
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
            held_state->system = 0;
        else {
            ((u8 *)&held_state->system)[0] = (u8)p->system;
            ((u8 *)&held_state->system)[1] = high;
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

u8 stage_desktop(const Desktop *s, const Desktop *sent, FullInput *p, u8 *pending)
{
    u8 changed = 0;
    for (int i = 0; i < 4; i++) {
        u8 group = diff_masks[i];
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
                p->key[0] = s->key[0];
                p->key[1] = s->key[1];
                p->key[2] = s->key[2];
                break;
            case CONSUMER:
                p->consumer = s->consumer;
                break;
            case SYSTEM:
                p->system = s->system;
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
        case 0:
            s->mouse = p->mouse;
            break;
        case 1:
            s->mods = p->mods;
            s->key[0] = p->key[0];
            s->key[1] = p->key[1];
            s->key[2] = p->key[2];
            break;
        case 2:
            s->consumer = p->consumer;
            break;
        case 3:
            s->system = p->system;
            break;
    }
}
