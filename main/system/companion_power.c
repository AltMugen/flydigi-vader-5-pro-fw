#include "power.h"
#include "settings.h"
#include "status.h"
#include "protocol/companion.h"
#include <stdbool.h>

static uint8_t power_code, link_code;
static uint8_t previous_link = UINT8_MAX;

static bool direct_mode(void)
{
    return link_state()->mode == 1 || link_state()->mode == 3;
}

static bool link_ready(uint8_t link)
{
    if (link != 2)
        return false;
    return link_state()->transport == 1;
}

static void update_pairing(uint8_t link)
{
    uint8_t mode = link_state()->mode;
    if ((mode == 2) | (mode == 4)) {
        if (previous_link == UINT8_MAX) {
            if (link_ready(link))
                request_pairing(0, 1);
        } else if (!link_state()->transport) {
            if (previous_link && !link)
                request_pairing(1, 0);
        } else if (!previous_link && link_ready(link)) {
            request_pairing(0, 1);
        }
        return;
    }
    if (direct_mode()) {
        if (link != 2) {
            if (previous_link == 2 && !link_state()->transport)
                request_pairing(1, 0);
            return;
        }
        if (link_state()->transport == 1)
            request_pairing(0, 1);
    }
}

static void update_power_flags(uint8_t charging)
{
    LinkState state = *link_state();
    state.charging = charging != 0;
    state.battery_low = power_code != 0;
    update_record(UPDATE_LINK, &state, sizeof state, 0);
    status_charging(state.charging);
    status_battery_low(state.battery_low);
}

void companion_status(uint8_t charging, uint8_t power, uint8_t link)
{
    power_code = power & 15;
    link_code = link;
    update_power_flags(charging);
    update_pairing(link);
    previous_link = link;
    release_interlock(power, link);
}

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

uint8_t charging_inactive(const Inputs *inputs)
{
    return link_state()->startup == 1 || !link_state()->charging;
}
