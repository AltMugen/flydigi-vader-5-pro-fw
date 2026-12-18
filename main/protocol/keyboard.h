#ifndef MAIN_KEYBOARD_H
#define MAIN_KEYBOARD_H

#include "input/inputs.h"

enum {
    MOUSE = 2, KEYBOARD = 4, SYSTEM_CONTROL = 8, CONSUMER_CONTROL = 16,
    KEYBOARD_MOUSE_MASK = MOUSE | KEYBOARD | SYSTEM_CONTROL | CONSUMER_CONTROL
};

static inline int8_t mouse_delta(int16_t value)
{
    if (value > INT8_MAX)
        return INT8_MAX;
    if (value < INT8_MIN)
        return INT8_MIN;
    return value;
}

void start_website_shortcut(void);
uint8_t website_shortcut(KeyboardMouse *out);
void save_keyboard(const KeyboardMouse *state);
void inject_keyboard(const KeyboardMouse *state);
uint8_t take_keyboard(KeyboardMouse *state);
uint8_t keyboard_report(uint8_t *out, uint8_t capacity);

#endif
