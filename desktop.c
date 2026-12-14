/* Desktop HID report packing and the three auxiliary USB IN endpoints. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "rf_layout.h"

extern void queue_reset(Queue *q);
#include "desktop.h"

FN(group_empty)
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

FN(desktop_empty)
int desktop_empty(const Desktop *s)
{
    return group_empty(MOUSE, s) && group_empty(KEYBOARD, s) && group_empty(CONSUMER, s) &&
           group_empty(SYSTEM, s);
}

FN(input_empty)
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

FN(group_equal)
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

FN(merge_desktop)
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

FN(clear_desktop)
void clear_desktop(Desktop *s)
{
    memset(s, 0, sizeof *s);
}

FN(stage_desktop)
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

FN(record_desktop)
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

static inline __attribute__((always_inline)) int write_endpoint(unsigned ep, const u8 *src, u8 n)
{
    if (IRQ_SOURCE & 8) {
        USB_EP_CTRL(ep) = 0;
    } else {
        if (!USB_HOST_CONNECTED)
            USB_EP_CTRL(ep) = 0;
        else {
            if (USB_EP_CTRL(ep) & USB_EP_BUSY)
                return 0;
            USB_EP_PTR(ep) = 0;
            for (u8 i = 0; i < n; i++)
                USB_EP_DATA(ep) = src[i];
            USB_EP_CTRL(ep) = 1;
        }
    }
    return 1;
}

FN(send_other)
int send_other(const u8 *src, u8 n)
{
    return write_endpoint(EP_OTHER, src, n);
}

FN(send_vendor)
int send_vendor(const u8 *src, u8 n)
{
    return write_endpoint(EP_VENDOR, src, n);
}

FN(send_desktop)
int send_desktop(const u8 *src, u8 n)
{
    return write_endpoint(EP_DESKTOP, src, n);
}

FN(send_keyboard)
int send_keyboard(u8 mods, const u8 *keys)
{
    u8 msg[9] = {0};
    msg[0] = 1;
    msg[1] = mods;
    msg[3] = keys[0];
    msg[4] = keys[1];
    msg[5] = keys[2];
    msg[6] = keys[3];
    msg[7] = keys[4];
    msg[8] = keys[5];
    return send_desktop(msg, 9);
}

FN(send_mouse)
int send_mouse(u8 buttons, int x, int y, int wheel)
{
    u8 msg[5];
    msg[0] = 3;
    if (x > 127)
        x = 127;
    else if (x < -127)
        x = -127;
    if (y > 127)
        y = 127;
    else if (y < -127)
        y = -127;
    if (wheel > 127)
        wheel = 127;
    else if (wheel < -127)
        wheel = -127;
    msg[1] = buttons & 31;
    msg[2] = x;
    msg[3] = y;
    msg[4] = wheel;
    return send_desktop(msg, 5);
}

FN(send_consumer)
int send_consumer(u8 buttons)
{
    u8 msg[3] = {0};
    msg[0] = 4;
    msg[1] = buttons;
    return send_desktop(msg, 3);
}

FN(send_system)
int send_system(u16 buttons)
{
    u8 msg[3];
    msg[0] = 5;
    msg[1] = buttons;
    msg[2] = (buttons >> 8) & 63;
    return send_desktop(msg, 3);
}

FN(reset_queues)
void reset_queues(void)
{
    queue_reset(&command_queue);
    queue_reset(&reply_queue);
}
