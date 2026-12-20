#include "input/triggers.h"
#include <string.h>

void trigger_guard_init(TriggerGuard *guard)
{
    if (guard)
        memset(guard, 0, sizeof *guard);
}

/* Whether a trigger lets the centers follow the sticks: it does not while it
 * is pulled, and not until it has been at rest for a second after that. A
 * trigger whose reading is not analog never holds them. */
static bool trigger_idle(TriggerGuard *guard, unsigned i, uint8_t value, bool analog,
                         uint16_t elapsed)
{
    if (!analog) {
        guard->held[i] = false;
        guard->timeout[i] = 0;
        return true;
    }

    if (value > 25) {
        guard->held[i] = true;
        guard->timeout[i] = 1000;
        return false;
    }
    if (guard->held[i]) {
        if (value) {
            guard->timeout[i] = 1000;
            return false;
        }
        if (guard->timeout[i] <= elapsed) {
            guard->timeout[i] = 0;
            guard->held[i] = false;
        } else {
            guard->timeout[i] -= elapsed;
            return false;
        }
    }
    return !guard->held[i];
}

void trigger_guard_update(TriggerGuard *guard, const int16_t *axes, uint8_t lt, uint8_t rt,
                          bool left_analog, bool right_analog, uint16_t ms, bool *idle)
{
    if (!guard || !idle)
        return;
    if (!ms)
        ms = 1;
    idle[0] = trigger_idle(guard, 0, lt, left_analog, ms);
    idle[1] = trigger_idle(guard, 1, rt, right_analog, ms);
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
