#include "system/input_step.h"
#include "base/clock.h"
#include "input/mode_switch.h"
#include "input/process.h"
#include "system/companion_power.h"
#include "system/connection_mode.h"
#include "system/mode_switch.h"
#include "system/settings.h"
#include "system/status.h"

/* Runs the input filters over a fresh sample and carries what they find to
 * the link state, the stored status and the mode logic. */

/* Whether the display board reported power the last time it was heard,
 * UINT8_MAX until it has been heard once. */
static uint8_t was_charging = UINT8_MAX;

void input_step_init(void)
{
    was_charging = UINT8_MAX;
}

static void update_companion(const CompanionInput *status)
{
    if (!status->valid)
        return;
    bool charging = status->power != 0;
    if (was_charging != charging) {
        was_charging = charging;
        status_charging(charging);
    }
    companion_status(status->active, status->power, status->link);
}

static void update_battery(Inputs *inputs)
{
    bool changed;
    if (!sample_battery(inputs, ticks(), device_status()->charging, device_status()->percent,
                        &changed))
        return;
    status_battery_level(true);
    if (changed)
        status_percent(inputs->battery_level);
}

void process_inputs(Inputs *inputs)
{
    smooth_axes(&inputs->axes);
    inputs->axes_valid = 1;
    update_companion(&inputs->companion);
    SwitchPosition position = inputs->switches.mode;
    if (debounce_switch(position))
        notify_mode_change(mode_for_switch(position, device_status()->mode));
    update_battery(inputs);
    inputs->sequence = count_sample();
}
