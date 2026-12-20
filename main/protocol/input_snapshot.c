/* The inputs of the last pass, kept for the diagnostic snapshots, and the
 * three legacy reports made from them. */
#include "protocol/input_snapshot.h"
#include "protocol/keyboard.h"
#include "base/bytes.h"
#include <string.h>

static struct {
    /* What the scheduler saved last. The two are always the same copy. */
    Inputs latest, reported;
    /* The legacy reports, made from the last inputs whose mapping was valid. */
    uint8_t controls[12];
    uint8_t feedback[4];
    uint8_t keyboard[8];
    /* What the keyboard report said last, to tell a release from a press. */
    uint16_t previous_key, previous_consumer, previous_system;
    uint8_t previous_buttons;
} saved;

/* The first byte of the keyboard report: which device the transition is on. */
enum { EVENT_KEY = 1, EVENT_MOUSE_BUTTON = 2, EVENT_CONSUMER = 3, EVENT_SYSTEM = 4 };

static uint8_t first_change(uint8_t changed)
{
    for (uint8_t i = 0; i < 8; ++i) {
        uint8_t bit = 1u << i;
        if (changed & bit)
            return bit;
    }
    return 0;
}

/* A key that is held is reported as pressed. With none held, the key of the
 * frame before is reported as released. */
static void key_transition(uint8_t *event, uint8_t kind, uint16_t held, uint16_t *previous)
{
    event[0] = kind;
    event[1] = held != 0;
    put_le16(event + 2, held ? held : *previous);
    *previous = held;
}

/* Report just the lowest changed bit, but remember every button. */
static void button_transition(uint8_t *event, uint8_t buttons)
{
    uint8_t mask = first_change(buttons ^ saved.previous_buttons);
    if (mask) {
        event[0] = EVENT_MOUSE_BUTTON;
        event[1] = (buttons & mask) != 0;
        event[2] = mask;
        event[3] = buttons;
    }
    saved.previous_buttons = buttons;
}

/* Controls and motor feedback describe the current frame. Keyboard and
 * system reports encode a single transition since the previous frame. */
static void update_legacy_reports(const Inputs *inputs)
{
    const Controls *c = &inputs->controls;
    const MappedControls *m = &c->mapped;
    put_le16(saved.controls + 0, m->buttons);
    put_le16(saved.controls + 2, m->sticks[0]);
    put_le16(saved.controls + 4, m->sticks[1]);
    put_le16(saved.controls + 6, m->sticks[2]);
    put_le16(saved.controls + 8, m->sticks[3]);
    saved.controls[10] = m->lt;
    saved.controls[11] = m->rt;
    saved.feedback[0] = m->left;
    saved.feedback[1] = m->right;
    saved.feedback[2] = c->left;
    saved.feedback[3] = c->right;

    const KeyboardMouse *k = &c->keyboard;
    uint8_t *event = saved.keyboard;
    uint8_t flags = k->flags;
    memset(event, 0, sizeof saved.keyboard);
    if (flags & KEYBOARD) {
        key_transition(event, EVENT_KEY, k->keys[0], &saved.previous_key);
        event[3] = k->modifiers;
    } else if (flags & MOUSE) {
        button_transition(event, k->mouse_buttons);
    } else if (flags & CONSUMER_CONTROL) {
        key_transition(event, EVENT_CONSUMER, k->consumer_keys, &saved.previous_consumer);
    } else if (flags & SYSTEM_CONTROL) {
        key_transition(event, EVENT_SYSTEM, k->system_keys, &saved.previous_system);
    }

    event[4] = mouse_delta(k->dx);
    event[5] = mouse_delta(k->dy);
    event[6] = (k->dx | k->dy) != 0;
    save_keyboard(k);
}

void save_inputs(const Inputs *inputs)
{
    if (!inputs)
        return;
    saved.latest = *inputs;
    saved.reported = *inputs;
    if (inputs->controls.mapped.valid)
        update_legacy_reports(inputs);
}

const Inputs *latest_inputs(void)
{
    return &saved.latest;
}

const Inputs *reported_inputs(void)
{
    return &saved.reported;
}

uint8_t read_legacy_controls(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof saved.controls)
        return 0;
    memcpy(out, saved.controls, sizeof saved.controls);
    return sizeof saved.controls;
}

uint8_t read_legacy_feedback(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof saved.feedback)
        return 0;
    memcpy(out, saved.feedback, sizeof saved.feedback);
    return sizeof saved.feedback;
}

uint8_t read_legacy_keyboard(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof saved.keyboard)
        return 0;
    memcpy(out, saved.keyboard, sizeof saved.keyboard);
    return sizeof saved.keyboard;
}
