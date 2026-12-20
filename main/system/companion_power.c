#include "power.h"
#include "settings.h"
#include "status.h"
#include "protocol/companion.h"
#include <stdbool.h>

static uint8_t power_code, link_code;
static uint8_t previous_link = UINT8_MAX;

static bool direct_mode(void)
{
    return on_dongle(link_state()->mode);
}

static bool link_ready(uint8_t link)
{
    if (link != 2)
        return false;
    return link_state()->transport == TRANSPORT_WIRELESS;
}

static void update_pairing(uint8_t link)
{
    uint8_t mode = link_state()->mode;
    if (on_bluetooth(mode)) {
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
        if (link_state()->transport == TRANSPORT_WIRELESS)
            request_pairing(0, 1);
    }
}

static void update_power_flags(uint8_t active)
{
    LinkState state = *link_state();
    state.active = active != 0;
    state.charging = power_code != 0;
    update_record(UPDATE_LINK, &state, sizeof state, 0);
    status_active(state.active);
    status_charging(state.charging);
}

void companion_status(uint8_t active, uint8_t power, uint8_t link)
{
    power_code = power & 15;
    link_code = link;
    update_power_flags(active);
    update_pairing(link);
    previous_link = link;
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

uint8_t controller_inactive(void)
{
    return link_state()->startup == 1 || !link_state()->active;
}
