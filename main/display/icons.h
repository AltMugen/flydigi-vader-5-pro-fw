#ifndef MAIN_ICONS_H
#define MAIN_ICONS_H

#include "display/board_client.h"
#include "display/display.h"
#include "system/companion_power.h"
#include "system/status.h"
#include <stdbool.h>
#include <stdint.h>

/* What the icons are drawn from besides the device status. */
typedef struct {
    DisplayMode mode;             /* what the display is asked to show */
    bool forced_transition;       /* a forced DISPLAY_TRANSITION is being asked for */
    CompanionLink companion_mode; /* companion_mode() */
    uint8_t companion_power;      /* companion_power() */
} IconContext;

/* The transport the display stands for: the cable in a dongle mode while the
 * display board reports a host on it, the controller's own otherwise. */
Transport icons_transport(const DeviceStatus *s, CompanionLink companion_mode);
/* Whether the board's indicator is lit. */
bool icons_indicator(const DeviceStatus *s, const IconContext *context);
/* What the board is told to show. Nothing but the arguments is read. */
BoardDisplay compose_display(const DeviceStatus *s, const IconContext *context);

#endif
