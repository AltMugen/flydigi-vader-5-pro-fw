#ifndef MAIN_KEYBOARD_H
#define MAIN_KEYBOARD_H

#include "input/inputs.h"
#include <stdbool.h>

static inline int8_t mouse_delta(int16_t value)
{
    if (value > INT8_MAX)
        return INT8_MAX;
    if (value < INT8_MIN)
        return INT8_MIN;
    return (int8_t)value;
}

void start_website_shortcut(void);
bool website_shortcut(KeyboardMouse *out);
void save_keyboard(const KeyboardMouse *state);
void inject_keyboard(const KeyboardMouse *state);
bool take_keyboard(KeyboardMouse *state);
uint8_t keyboard_report(uint8_t *out, uint8_t capacity);

#endif
