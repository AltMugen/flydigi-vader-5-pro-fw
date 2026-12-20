#include "system/state.h"
#include "display/indication.h"
#include "system/mode_switch.h"
#include "system/state_select.h"
#include "system/status.h"
#include "system/transitions.h"

/* The state the scheduler runs. boot.c sets the first one with set_state();
 * after that only update_state() changes it. */
static RunState active_state;

RunState requested_state(void)
{
    const DeviceStatus *s = device_status();
    return select_state(s->stage, s->power, s->mode, s->transport);
}

RunState current_state(void)
{
    return active_state;
}

void set_state(RunState state)
{
    active_state = state;
}

RunState update_state(void)
{
    if (active_state == STATE_BOOT || transition_busy())
        return active_state;
    RunState next = requested_state();
    RunState previous = active_state;
    if (previous == next)
        return next;
    if ((can_resume(previous, next) && resume_pending()) || transition(previous, next)) {
        active_state = next;
        return next;
    }
    return active_state;
}
