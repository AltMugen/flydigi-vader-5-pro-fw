#include "display/indication.h"
#include "protocol/events.h"
#include "protocol/profiles.h"
#include "protocol/signals.h"
#include "control/input_step.h"
#include "system/settings.h"
#include <stddef.h>

/* What system/settings.h tells the rest of the firmware. */

void settings_loading(void)
{
    input_step_init();
}

void settings_mapping_changed(void)
{
    notify_mapping();
}

void settings_lighting_changed(void)
{
    post_link_ready();
}

void settings_resolution_changed(void)
{
    signal_connected();
}

/* The group and the codes of the events a host gets. */
enum { EVENTS_SETTINGS = 1, EVENT_SLOT = 0x10, EVENT_RESET = 0x30 };

void settings_change_done(ChangeOp operation, uint8_t source, uint8_t value)
{
    if (operation == SELECT_SLOT)
        queue_event(EVENTS_SETTINGS, EVENT_SLOT, source, value, NULL, 0);
    else if (operation == RESET_SETTINGS)
        queue_event(EVENTS_SETTINGS, EVENT_RESET, value, 0, NULL, 0);
}

void settings_host_slot_done(uint8_t slot, bool selected)
{
    profile_select_done(slot, selected);
}
