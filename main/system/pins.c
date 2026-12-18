#include <stdint.h>

void pins_sleep(void);
void pins_idle(void);
void pins_active(void);

void set_pin_mode(uint8_t mode)
{
    void (*modes[])(void) = {pins_sleep, pins_idle, pins_active};
    if (mode < 3)
        modes[mode]();
}
