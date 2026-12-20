#include "power.h"
#include "settings.h"
#include "status.h"
#include "protocol/companion.h"
#include <stdbool.h>

static uint8_t power_code, link_code;
static uint8_t previous_link = UINT8_MAX;

/* What the display board reports as its link. Only two values are told
 * apart here: 0 is taken as nothing on the cable and 2 as a host on it. What
 * 1 stands for is not known. */
typedef enum { COMPANION_LINK_NONE = 0, COMPANION_LINK_HOST = 2 } CompanionLink;

static bool direct_mode(void)
{
    return on_dongle(device_status()->mode);
}

/* A host has appeared on the cable while the controller is on the radio. */
static bool link_ready(uint8_t link)
{
    if (link != COMPANION_LINK_HOST)
        return false;
    return device_status()->transport == TRANSPORT_WIRELESS;
}

/* Moves the controller between the cable and the radio as the display board
 * sees a host come and go on the cable. In the Bluetooth modes it moves on a
 * change of the report: to the cable when a host appears, which the first
 * report after a start may already show, and back to the radio, searching,
 * when the cable reports nothing. In the dongle modes it moves to the cable
 * for as long as a host is reported and back when that report ends. The NS
 * and Flashplay modes are left alone. previous_link is the report before
 * this one, UINT8_MAX until there has been one. */
static void update_pairing(uint8_t link)
{
    uint8_t mode = device_status()->mode;
    if (on_bluetooth(mode)) {
        if (previous_link == UINT8_MAX) {
            if (link_ready(link))
                request_pairing(TRANSPORT_CABLE, LINK_CONNECTED);
        } else if (device_status()->transport == TRANSPORT_CABLE) {
            if (previous_link != COMPANION_LINK_NONE && link == COMPANION_LINK_NONE)
                request_pairing(TRANSPORT_WIRELESS, LINK_SEARCHING);
        } else if (previous_link == COMPANION_LINK_NONE && link_ready(link)) {
            request_pairing(TRANSPORT_CABLE, LINK_CONNECTED);
        }
        return;
    }
    if (direct_mode()) {
        if (link != COMPANION_LINK_HOST) {
            if (previous_link == COMPANION_LINK_HOST &&
                device_status()->transport == TRANSPORT_CABLE)
                request_pairing(TRANSPORT_WIRELESS, LINK_SEARCHING);
            return;
        }
        if (device_status()->transport == TRANSPORT_WIRELESS)
            request_pairing(TRANSPORT_CABLE, LINK_CONNECTED);
    }
}

static void update_power_flags(uint8_t active)
{
    status_active(active != 0);
    status_charging(power_code != 0);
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
    return device_status()->resume == 1 || !device_status()->active;
}
