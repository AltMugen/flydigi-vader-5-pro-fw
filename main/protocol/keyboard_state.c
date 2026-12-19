#include "keyboard.h"

static KeyboardMouse current;
KeyboardMouse sent_keyboard;
static KeyboardMouse injected;
static uint8_t pending;
uint8_t keyboard_status;
uint8_t keyboard_sequence;

void save_keyboard(const KeyboardMouse *state)
{
    if (state)
        current = *state;
}

void inject_keyboard(const KeyboardMouse *state)
{
    if (!state)
        return;
    injected = *state;
    injected.flags &= GROUP_DESKTOP;
    pending = 1;
}

uint8_t take_keyboard(KeyboardMouse *state)
{
    if (!state || !pending)
        return 0;
    *state = injected;
    pending = 0;
    return 1;
}

uint8_t keyboard_report(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < 24)
        return 0;
    out[0] = keyboard_sequence;
    out[1] = current.flags;
    out[2] = current.consumer_keys;
    out[3] = current.system_bytes[0];
    out[4] = current.system_bytes[1];
    out[5] = current.mouse_buttons;
    out[6] = mouse_delta(current.dx);
    out[7] = mouse_delta(current.dy);
    out[8] = current.modifiers;
    out[9] = current.keys[0];
    out[10] = current.keys[1];
    out[11] = current.keys[2];
    out[12] = sent_keyboard.flags;
    out[13] = sent_keyboard.consumer_keys;
    out[14] = sent_keyboard.system_bytes[0];
    out[15] = sent_keyboard.system_bytes[1];
    out[16] = sent_keyboard.mouse_buttons;
    out[17] = mouse_delta(sent_keyboard.dx);
    out[18] = mouse_delta(sent_keyboard.dy);
    out[19] = sent_keyboard.modifiers;
    out[20] = sent_keyboard.keys[0];
    out[21] = sent_keyboard.keys[1];
    out[22] = sent_keyboard.keys[2];
    out[23] = keyboard_status | (pending ? 0x80 : 0);
    return 24;
}
