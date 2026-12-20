#include "input/debounce.h"

/* Scans in a row at one level before the value follows it. */
enum { DEBOUNCE_SAMPLES = 8 };

void debounce_init(Debounce *button)
{
    if (button) {
        button->high = button->low = 0;
        button->value = UINT8_MAX;
    }
}

uint8_t debounce(Debounce *button, uint8_t pressed)
{
    if (!button)
        return UINT8_MAX;
    if (!pressed) {
        if (button->low < DEBOUNCE_SAMPLES)
            ++button->low;
        button->high = 0;
        if (button->low >= DEBOUNCE_SAMPLES)
            button->value = 0;
    } else {
        if (button->high < DEBOUNCE_SAMPLES)
            ++button->high;
        button->low = 0;
        if (button->high >= DEBOUNCE_SAMPLES)
            button->value = 1;
    }
    return button->value;
}
