#include "system/companion_power.h"
#include "system/settings.h"
#include "system/status.h"
#include "protocol/companion.h"
#include <stdbool.h>

static struct {
    /* What the display board reported last: where its power comes from, in
     * the low four bits of the byte, and its link. */
    uint8_t power, link;
    /* The link it reported before that, UINT8_MAX until it has reported. */
    uint8_t previous_link;
} companion = {.previous_link = UINT8_MAX};

void companion_power_init(void)
{
    companion.power = 0;
    companion.link = 0;
    companion.previous_link = UINT8_MAX;
}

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

static void update_power_flags(uint8_t active)
{
    status_active(active != 0);
    status_charging(companion.power != 0);
}

void companion_status(uint8_t active, uint8_t power, uint8_t link)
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

uint8_t companion_mode(void)
{
    return companion.link;
}

bool controller_inactive(void)
{
    return device_status()->resume == 1 || !device_status()->active;
}
