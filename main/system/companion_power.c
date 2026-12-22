#include "system/companion_power.h"
#include "base/ram_code.h"
#include "system/change_queue.h"
#include "system/status.h"
#include <stdbool.h>

static struct {
    /* What the display board reported last: where its power comes from, in
     * the low four bits of the byte, and its link. */
    uint8_t power;
    CompanionLink link;
    /* The link it reported before that, UINT8_MAX until it has reported. */
    uint8_t previous_link;
} companion = {.previous_link = UINT8_MAX};

void companion_power_init(void)
{
    companion.power = 0;
    companion.link = COMPANION_LINK_NONE;
    companion.previous_link = UINT8_MAX;
}

static bool direct_mode(void)
{
    return on_dongle(device_status()->mode);
}

/* A host has appeared on the cable while the controller is on the radio. */
static bool link_ready(CompanionLink link)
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
static void update_pairing(CompanionLink link)
{
    ConnectionMode mode = device_status()->mode;
    if (on_bluetooth(mode)) {
        if (companion.previous_link == UINT8_MAX) {
            if (link_ready(link))
                request_pairing(TRANSPORT_CABLE, LINK_CONNECTED);
        } else if (device_status()->transport == TRANSPORT_CABLE) {
            if (companion.previous_link != COMPANION_LINK_NONE && link == COMPANION_LINK_NONE)
                request_pairing(TRANSPORT_WIRELESS, LINK_SEARCHING);
        } else if (companion.previous_link == COMPANION_LINK_NONE && link_ready(link)) {
            request_pairing(TRANSPORT_CABLE, LINK_CONNECTED);
        }
        return;
    }
    if (direct_mode()) {
        if (link != COMPANION_LINK_HOST) {
            if (companion.previous_link == COMPANION_LINK_HOST &&
                device_status()->transport == TRANSPORT_CABLE)
                request_pairing(TRANSPORT_WIRELESS, LINK_SEARCHING);
            return;
        }
        if (device_status()->transport == TRANSPORT_WIRELESS)
            request_pairing(TRANSPORT_CABLE, LINK_CONNECTED);
    }
}

static void update_power_flags(bool active)
{
    status_active(active);
    status_charging(companion.power != 0);
}

RAM_CODE void companion_status(bool active, uint8_t power, CompanionLink link)
{
    companion.power = power & 15;
    companion.link = link;
    update_power_flags(active);
    update_pairing(link);
    companion.previous_link = link;
}

uint8_t companion_power(void)
{
    return companion.power;
}

bool companion_powered(void)
{
    return companion.power == 1 || companion.power == 2;
}

CompanionLink companion_mode(void)
{
    return companion.link;
}

bool controller_inactive(void)
{
    return device_status()->resume || !device_status()->active;
}
