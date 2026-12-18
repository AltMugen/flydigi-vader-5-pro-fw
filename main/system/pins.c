#include "driver/pins.h"

void set_pin_mode(uint8_t mode)
{
    void (*modes[])(void) = {pins_sleep, pins_idle, pins_active};
    if (mode < 3)
        modes[mode]();
}
