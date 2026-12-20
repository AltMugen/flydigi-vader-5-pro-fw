#ifndef MAIN_ICONS_H
#define MAIN_ICONS_H

#include "display/display.h"
#include "protocol/board.h"
#include "system/status.h"
#include <stdbool.h>
#include <stdint.h>

/* What the icons are drawn from besides the device status. */
typedef struct {
    DisplayMode mode;        /* what the display is asked to show */
    bool forced_transition;  /* a forced DISPLAY_TRANSITION is being asked for */
    uint8_t companion_mode;  /* companion_mode() */
    uint8_t companion_power; /* companion_power() */
} IconContext;

/* The Transport the display stands for: none on the dongle while the
 * controller has no transport or the companion reports mode 2. */
uint8_t icons_transport(const DeviceStatus *s, uint8_t companion_mode);
/* Whether the board's indicator is lit. */
bool icons_indicator(const DeviceStatus *s, const IconContext *context);
/* What the board is told to show. Nothing but the arguments is read. */
BoardDisplay compose_display(const DeviceStatus *s, const IconContext *context);

#endif
