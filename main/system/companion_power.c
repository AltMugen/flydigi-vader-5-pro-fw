#include "power.h"
#include "events.h"
#include "status.h"
#include "protocol/companion.h"

uint8_t power_code, link_code;
static uint16_t startup_delay = 200;
uint8_t previous_link = UINT8_MAX;
static uint8_t previous_low = UINT8_MAX;
static uint32_t previous_buttons = UINT32_MAX;

uint8_t companion_power(void)
{
    return power_code;
}

uint8_t companion_powered(void)
{
    return power_code == 1 || power_code == 2;
}

uint8_t companion_mode(void)
{
    return link_code;
}

void companion_power_init(void)
{
}

uint8_t charging_inactive(const Inputs *inputs)
{
    return link_state()->startup == 1 || !link_state()->charging;
}

void watch_power_input(const Inputs *inputs)
{
    if (!charging_inactive(inputs) || link_state()->cable || !link_state()->battery_low)
        return;
    if (startup_delay) {
        --startup_delay;
        return;
    }
    uint8_t low = link_state()->battery_low;
    if (previous_low == low) {
        uint32_t buttons = inputs->controls.buttons.mask;
        if (previous_buttons == UINT32_MAX || !(buttons & ~previous_buttons)) {
            previous_buttons = buttons;
            return;
        }
    } else {
        previous_low = low;
    }
    previous_buttons = inputs->controls.buttons.mask;
    record_event(7, 1, 0);
}
