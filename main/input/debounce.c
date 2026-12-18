#include "debounce.h"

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
        if (button->low < 8)
            ++button->low;
        button->high = 0;
        if (button->low >= 8)
            button->value = 0;
    } else {
        if (button->high < 8)
            ++button->high;
        button->low = 0;
        if (button->high >= 8)
            button->value = 1;
    }
    return button->value;
}
