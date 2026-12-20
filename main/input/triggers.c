#include "input/triggers.h"
#include <string.h>

void trigger_guard_init(TriggerGuard *guard)
{
    if (guard)
        memset(guard, 0, sizeof *guard);
}

/* Allow automatic centering again after a second at rest. */
enum { TRIGGER_HELD = -1, TRIGGER_IDLE = 1 };

static int center_status(TriggerGuard *guard, unsigned i, uint8_t value, bool analog,
                         uint16_t elapsed)
{
    if (!analog) {
        guard->held[i] = false;
        guard->timeout[i] = 0;
        return TRIGGER_IDLE;
    }

    if (value > 25) {
        guard->held[i] = true;
        guard->timeout[i] = 1000;
        return TRIGGER_HELD;
    }
    if (guard->held[i]) {
        if (value) {
            guard->timeout[i] = 1000;
            return TRIGGER_HELD;
        }
        if (guard->timeout[i] <= elapsed) {
            guard->timeout[i] = 0;
            guard->held[i] = false;
        } else {
            guard->timeout[i] -= elapsed;
            return TRIGGER_HELD;
        }
    }
    return guard->held[i] ? TRIGGER_HELD : TRIGGER_IDLE;
}

void trigger_guard_update(TriggerGuard *guard, const int16_t *axes, uint8_t lt, uint8_t rt,
                          bool left_analog, bool right_analog, uint16_t ms, bool *idle)
{
    if (!guard || !idle)
        return;
    if (!ms)
        ms = 1;
    idle[0] = center_status(guard, 0, lt, left_analog, ms) == TRIGGER_IDLE;
    idle[1] = center_status(guard, 1, rt, right_analog, ms) == TRIGGER_IDLE;
}

void trigger_stops_init(TriggerStops *stops)
{
    memset(stops, 0, sizeof *stops);
}

/* A digital press overrides the analog reading. After release, ignore
 * travel until it exceeds the value at the stop by more than 50. */
static inline bool apply_stop(TriggerStops *stops, unsigned i, bool down, uint8_t *value)
{
    if (down) {
        stops->pressed[i] = true;
        stops->threshold[i] = *value;
        *value = UINT8_MAX;
        return false;
    }
    if (stops->pressed[i]) {
        if (*value > stops->threshold[i] + 50u)
            stops->pressed[i] = false;
        else {
            *value = 0;
            return false;
        }
    }
    return true;
}

TriggerValues trigger_stops(TriggerStops *stops, bool left, uint8_t lt, bool right, uint8_t rt)
{
    TriggerValues result;
    result.left_analog = apply_stop(stops, 0, left, &lt);
    result.left = lt;
    result.right_analog = apply_stop(stops, 1, right, &rt);
    result.right = rt;
    return result;
}
