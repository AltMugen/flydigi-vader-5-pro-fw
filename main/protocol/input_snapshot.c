/* The inputs of the last pass, kept for the diagnostic snapshots, and the
 * three legacy reports made from them. */
#include "protocol/legacy.h"
#include "protocol/keyboard.h"
#include <string.h>

/* The legacy input queries read a snapshot saved by the scheduler. */
static Inputs latest, reported;

static uint8_t legacy_controls[12];
static uint8_t legacy_feedback[4];
static uint8_t legacy_keyboard[8];

static uint8_t previous_key, previous_buttons, previous_consumer;
static uint16_t previous_system;

static void put16(uint8_t *out, uint16_t value)
{
    out[0] = value;
    out[1] = value >> 8;
}

static uint8_t first_change(uint8_t changed)
{
    for (uint8_t i = 0; i < 8; ++i) {
        uint8_t bit = 1u << i;
        if (changed & bit)
            return bit;
    }
    return 0;
}

/* Controls and motor feedback describe the current frame. Keyboard and
 * system reports encode a single transition since the previous frame. */
void update_legacy_reports(const Inputs *inputs)
{
    const Controls *c = &inputs->controls;
    const MappedControls *m = &c->mapped;
    put16(legacy_controls + 0, m->buttons);
    put16(legacy_controls + 2, m->sticks[0]);
    put16(legacy_controls + 4, m->sticks[1]);
    put16(legacy_controls + 6, m->sticks[2]);
    put16(legacy_controls + 8, m->sticks[3]);
    legacy_controls[10] = m->lt;
    legacy_controls[11] = m->rt;
    legacy_feedback[0] = m->left;
    legacy_feedback[1] = m->right;
    legacy_feedback[2] = c->left;
    legacy_feedback[3] = c->right;

    const KeyboardMouse *k = &c->keyboard;
    uint8_t *event = legacy_keyboard;
    uint8_t flags = k->flags;
    memset(event, 0, sizeof legacy_keyboard);
    if (flags & KEYBOARD) {
        uint8_t key, down;
        if (k->keys[0]) {
            key = k->keys[0];
            down = 1;
        } else {
            key = previous_key;
            down = 0;
        }
        previous_key = k->keys[0];
        event[0] = 1;
        event[1] = down;
        event[2] = key;
        event[3] = k->modifiers;
    } else if (flags & MOUSE) {
        /* Report just the lowest changed bit, but remember every button. */
        uint8_t changed = k->mouse_buttons ^ previous_buttons;
        uint8_t mask = first_change(changed);
        if (mask) {
            event[0] = 2;
            event[1] = (k->mouse_buttons & mask) != 0;
            event[2] = mask;
            event[3] = k->mouse_buttons;
        }
        previous_buttons = k->mouse_buttons;
    } else if (flags & CONSUMER_CONTROL) {
        uint8_t key, down;
        if (k->consumer_keys) {
            key = k->consumer_keys;
            down = 1;
        } else {
            key = previous_consumer;
            down = 0;
        }
        previous_consumer = k->consumer_keys;
        event[0] = 3;
        event[1] = down;
        event[2] = key;
    } else if (flags & SYSTEM_CONTROL) {
        uint16_t key;
        uint8_t down;
        if (!k->system_keys) {
            key = previous_system;
            down = 0;
        } else {
            key = k->system_keys;
            down = 1;
        }
        previous_system = k->system_keys;
        event[0] = 4;
        event[1] = down;
        put16(event + 2, key);
    }

    event[4] = mouse_delta(k->dx);
    event[5] = mouse_delta(k->dy);
    uint8_t moving = 0;
    if ((k->dx | k->dy) != 0)
        moving = 1;
    event[6] = moving;
    save_keyboard(k);
}

void save_inputs(const Inputs *inputs)
{
    if (!inputs)
        return;
    latest = *inputs;
    reported = *inputs;
    if (inputs->controls.mapped.valid)
        update_legacy_reports(inputs);
}

const Inputs *latest_inputs(void)
{
    return &latest;
}

const Inputs *reported_inputs(void)
{
    return &reported;
}

uint8_t read_legacy_controls(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_controls)
        return 0;
    memcpy(out, legacy_controls, sizeof legacy_controls);
    return sizeof legacy_controls;
}

uint8_t read_legacy_feedback(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_feedback)
        return 0;
    memcpy(out, legacy_feedback, sizeof legacy_feedback);
    return sizeof legacy_feedback;
}

uint8_t read_legacy_keyboard(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_keyboard)
        return 0;
    memcpy(out, legacy_keyboard, sizeof legacy_keyboard);
    return sizeof legacy_keyboard;
}
