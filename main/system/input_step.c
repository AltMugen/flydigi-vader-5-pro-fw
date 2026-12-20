#include "input_step.h"
#include "power.h"
#include "settings.h"
#include "status.h"
#include "driver/delay.h"
#include "protocol/companion.h"
#include "protocol/modes.h"

/* Runs the input filters over a fresh sample and carries what they find to
 * the link state, the stored status and the mode logic. */

static uint8_t was_charging = UINT8_MAX;

static void update_companion(const CompanionInput *status)
{
    if (!status->valid)
        return;
    uint8_t charging = status->power != 0;
    if (was_charging != charging) {
        was_charging = charging;
        LinkState link = *link_state();
        link.charging = charging;
        update_record(UPDATE_LINK, &link, sizeof link, 0);
        status_charging(charging);
    }
    companion_status(status->active, status->power, status->link);
}

static void update_battery(Inputs *inputs)
{
    bool changed;
    if (!sample_battery(inputs, ticks(), link_state()->charging, link_state()->percent, &changed))
        return;
    status_battery_level(1);
    if (changed) {
        LinkState link = *link_state();
        link.percent = inputs->battery_level;
        update_record(UPDATE_LINK, &link, sizeof link, 0);
        status_percent(inputs->battery_level);
    }
}

void process_inputs(Inputs *inputs)
{
    smooth_inputs(inputs);
    update_companion(&inputs->companion);
    uint8_t position = inputs->switches.mode;
    if (debounce_switch(position))
        notify_mode_change(mode_for_switch(position, link_state()->mode));
    update_battery(inputs);
    count_inputs(inputs);
}
