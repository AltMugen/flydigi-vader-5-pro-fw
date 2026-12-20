#include "input/triggers.h"
#include <string.h>

void trigger_guard_init(TriggerGuard *guard)
{
    if (guard)
        memset(guard, 0, sizeof *guard);
}

/* Allow automatic centering again after a second at rest. */
enum { TRIGGER_HELD = -1, TRIGGER_IDLE = 1 };

static int center_status(TriggerGuard *guard, unsigned i, uint8_t value, uint8_t analog,
                         uint16_t elapsed)
{
    if (!analog) {
        guard->held[i] = 0;
        guard->timeout[i] = 0;
        return TRIGGER_IDLE;
    }

    if (value > 25) {
        guard->held[i] = 1;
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
            guard->held[i] = 0;
        } else {
            guard->timeout[i] -= elapsed;
            return TRIGGER_HELD;
        }
    }
    return guard->held[i] ? TRIGGER_HELD : TRIGGER_IDLE;
}

void trigger_guard_update(TriggerGuard *guard, const int16_t *axes, uint8_t lt, uint8_t rt,
                          uint8_t left_analog, uint8_t right_analog, uint16_t ms, uint8_t *idle)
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
static inline uint8_t apply_stop(TriggerStops *stops, unsigned i, uint8_t down, uint8_t *value)
{
    if (down) {
        stops->pressed[i] = 1;
        stops->threshold[i] = *value;
        *value = UINT8_MAX;
        return 0;
    }
    if (stops->pressed[i]) {
        if (*value > stops->threshold[i] + 50u)
            stops->pressed[i] = 0;
        else {
            *value = 0;
            return 0;
        }
    }
    return 1;
}

TriggerValues trigger_stops(TriggerStops *stops, uint8_t left, uint8_t lt, uint8_t right,
                            uint8_t rt)
{
    TriggerValues result;
    result.left_analog = apply_stop(stops, 0, left, &lt);
    result.left = lt;
    result.right_analog = apply_stop(stops, 1, right, &rt);
    result.right = rt;
    return result;
}
