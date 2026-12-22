/* The inputs of the last pass, kept for the diagnostic snapshots, and the
 * three legacy reports made from them. */
#include "protocol/input_snapshot.h"
#include "base/ram_code.h"
#include "protocol/keyboard.h"
#include <string.h>

static struct {
    /* What the scheduler saved last. The two are always the same copy. */
    Inputs latest, reported;
    /* Made from the last inputs whose mapping was valid. */
    LegacyReports reports;
    /* What the keyboard report said last, to tell a release from a press. */
    uint16_t previous_key, previous_consumer, previous_system;
    uint8_t previous_buttons;
} saved;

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
static void key_transition(LegacyKeyboard *event, TransitionDevice device, uint16_t held,
                           uint16_t *previous)
{
    event->device = device;
    event->pressed = held != 0;
    event->usage = held ? held : *previous;
    *previous = held;
}

/* Report just the lowest changed bit, but remember every button. */
static void button_transition(LegacyKeyboard *event, uint8_t buttons)
{
    uint8_t mask = first_change(buttons ^ saved.previous_buttons);
    if (mask) {
        event->device = TRANSITION_MOUSE_BUTTON;
        event->pressed = (buttons & mask) != 0;
        event->buttons.changed = mask;
        event->buttons.held = buttons;
    }
    saved.previous_buttons = buttons;
}

/* The device that comes first in the flags hides the others. */
static LegacyKeyboard keyboard_transition(const KeyboardMouse *k)
{
    LegacyKeyboard event;
    memset(&event, 0, sizeof event);
    if (k->flags & KEYBOARD) {
        key_transition(&event, TRANSITION_KEY, k->keys[0], &saved.previous_key);
        event.key.modifiers = k->modifiers;
    } else if (k->flags & MOUSE) {
        button_transition(&event, k->mouse_buttons);
    } else if (k->flags & CONSUMER_CONTROL) {
        key_transition(&event, TRANSITION_CONSUMER, k->consumer_keys, &saved.previous_consumer);
    } else if (k->flags & SYSTEM_CONTROL) {
        key_transition(&event, TRANSITION_SYSTEM, k->system_keys, &saved.previous_system);
    }
    event.dx = mouse_delta(k->dx);
    event.dy = mouse_delta(k->dy);
    event.moved = (k->dx | k->dy) != 0;
    return event;
}

/* Controls and motor feedback describe the current frame. Keyboard and
 * system reports encode a single transition since the previous frame. */
static void update_legacy_reports(const Inputs *inputs)
{
    const Controls *c = &inputs->controls;
    const MappedControls *m = &c->mapped;
    LegacyControls *controls = &saved.reports.controls;
    controls->buttons = m->buttons;
    memcpy(controls->sticks, m->sticks, sizeof controls->sticks);
    controls->lt = m->lt;
    controls->rt = m->rt;
    saved.reports.feedback = (LegacyFeedback){
        .mapped_left = m->left, .mapped_right = m->right, .left = c->left, .right = c->right};
    saved.reports.keyboard = keyboard_transition(&c->keyboard);
    save_keyboard(&c->keyboard);
}

RAM_CODE void save_inputs(const Inputs *inputs)
{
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

const LegacyReports *legacy_reports(void)
{
    return &saved.reports;
}
