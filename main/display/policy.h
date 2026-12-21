#ifndef MAIN_POLICY_H
#define MAIN_POLICY_H

#include "display/display.h"
#include "display/dock_state.h"
#include "system/status.h"
#include <stdbool.h>
#include <stdint.h>

/* What the lights stand for. Also kept in DeviceStatus.extra. */
typedef enum {
    IND_IDLE,
    IND_DOCK_CONNECTED,
    IND_CHARGING,
    IND_CHARGING_LOW,
    IND_DOCK_CHARGING,
    IND_DOCK_LIGHTS,
    IND_UNSET
} IndicationMode;

/* The functions here read nothing but their arguments. */

/* Whether the profile's own lights are due: the link is LINK_CONNECTED, or a
 * dongle mode is on the cable, and the controller is not charging while
 * off. */
bool policy_profile_active(const DeviceStatus *state);
/* Whether this indication shows the colours the dock asked for. */
bool policy_dock_lights(IndicationMode mode);
/* What to indicate for this dock and power state, and whether it counts as
 * charging on the dock. IND_UNSET leaves the indication as it is. */
IndicationMode choose_indication(const DockState *dock, const DeviceStatus *state, bool *on_dock);
/* What the display shows for an indication when nothing overrides it. */
DisplayMode choose_display(IndicationMode mode, const DeviceStatus *state);

#endif
