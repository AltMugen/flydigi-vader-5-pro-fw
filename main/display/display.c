#include "display/display.h"
#include "lighting/animation.h"
#include "protocol/board.h"
#include "protocol/companion.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

/* The statics below are still separate variables, in this order: the
 * emulator tests find them by name, and some by the bytes that follow them. */

/* What the board was last told to show. The mode is the one asked for by
 * set_display() or force_display(); previous is what the board accepted,
 * display_valid says that it still holds, and sequence counts the frames the
 * board accepted. */
static uint8_t display_mode = DISPLAY_PROFILE;
static uint8_t display_set, forced;
static uint32_t sequence;
static BoardDisplay previous;
static uint8_t display_valid;

static bool direct_mode(const DeviceStatus *s)
{
    return on_dongle(s->mode);
}

uint8_t display_transport(const DeviceStatus *s)
{
    if (direct_mode(s) && (!s->transport || companion_mode() == 2))
        return 0;
    return s->transport;
}

static uint8_t transport_icon(void)
{
    const DeviceStatus *s = device_status();
    uint8_t transport = display_transport(s);
    uint8_t group = 0x10;
    if (transport)
        group = direct_mode(s) ? 0x20 : 0x30;
    uint8_t index = s->mode - 3;
    return group | (index < 4 ? button_leds[index] : 1);
}

static uint8_t link_icon(const DeviceStatus *s)
{
    uint8_t transport = display_transport(s);
    if (!transport && on_dongle(s->mode))
        return 1;
    return s->link;
}

uint8_t board_indicator(void)
{
    const DeviceStatus *s = device_status();
    if (s->resume == 1)
        return 0;
    if (!s->active && (s->charging || s->cable))
        return 0;
    if (display_set && forced && display_mode == DISPLAY_TRANSITION)
        return 1;
    if (link_icon(s) == 1 || (direct_mode(s) && companion_mode() == 2))
        return 1;
    if (!s->transport)
        return 1;
    /* The remote path samples the power flags again after querying the board. */
    if (!s->active && (s->charging || s->cable))
        return 0;
    return 1;
}

static uint8_t battery_icon(void)
{
    const DeviceStatus *s = device_status();
    uint8_t power = s->charging;
    uint8_t remote = companion_power();
    uint8_t level = s->percent & 15;
    if (s->resume != 1 && s->active && s->transport != TRANSPORT_INJECTED)
        power = 0;
    else if (remote == 1 || remote == 2)
        power = remote;
    power &= 15;
    if (!device_status()->battery_level && power == 0)
        level = 2;
    return power << 4 | level;
}

void update_display(uint8_t force)
{
    BoardDisplay state;
    state.transport = transport_icon();
    state.link = link_icon(device_status());
    state.enabled = board_indicator();
    state.battery = battery_icon();
    state.mode = display_set ? display_mode : DISPLAY_PROFILE;
    if (!force && display_valid && memcmp(&state, &previous, sizeof state) == 0)
        return;
    if (board_display(&state)) {
        previous = state;
        display_valid = 1;
        ++sequence;
    }
}

/* A forced DISPLAY_TRANSITION also keeps the board's indicator on, see
 * board_indicator(). */
static void request_display(uint8_t mode, bool force)
{
    if (mode > DISPLAY_CALIBRATION)
        return;
    display_mode = mode;
    display_set = 1;
    forced = force;
}

void set_display(uint8_t mode)
{
    request_display(mode, false);
}

void force_display(uint8_t mode)
{
    request_display(mode, true);
}

void display_invalidate(void)
{
    display_valid = 0;
}

uint32_t start_display(uint8_t mode)
{
    force_display(mode);
    display_valid = 0;
    return sequence;
}

int display_ready(uint8_t mode, uint32_t before)
{
    return mode <= DISPLAY_CALIBRATION && display_valid && previous.mode == mode &&
           sequence != before;
}
