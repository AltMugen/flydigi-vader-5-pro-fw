#include "input/triggers.h"
#include "base/ram_code.h"
#include <string.h>

void trigger_guard_init(TriggerGuard *guard)
{
    memset(guard, 0, sizeof *guard);
}

/* Whether a trigger lets the centers follow the sticks: it does not while it
 * is pulled, and not until it has been at rest for a second after that. A
 * trigger whose reading is not analog never holds them. */
static bool trigger_idle(TriggerGuard *guard, Side side, uint8_t value, bool analog,
                         uint16_t elapsed)
{
    if (!analog) {
        guard->held[side] = false;
        guard->timeout[side] = 0;
        return true;
    }

    if (value > 25) {
        guard->held[side] = true;
        guard->timeout[side] = 1000;
        return false;
    }
    if (guard->held[side]) {
        if (value) {
            guard->timeout[side] = 1000;
            return false;
        }
        if (guard->timeout[side] <= elapsed) {
            guard->timeout[side] = 0;
            guard->held[side] = false;
        } else {
            guard->timeout[side] -= elapsed;
            return false;
        }
    }
    return !guard->held[side];
}

RAM_CODE void trigger_guard_update(TriggerGuard *guard, const int16_t *axes, uint8_t lt, uint8_t rt,
                                   bool lt_analog, bool rt_analog, uint16_t ms, bool *idle)
{
    if (!ms)
        ms = 1;
    idle[LEFT] = trigger_idle(guard, LEFT, lt, lt_analog, ms);
    idle[RIGHT] = trigger_idle(guard, RIGHT, rt, rt_analog, ms);
}

void trigger_stops_init(TriggerStops *stops)
{
    memset(stops, 0, sizeof *stops);
}

/* A digital press overrides the analog reading. After release, ignore
 * travel until it exceeds the value at the stop by more than 50. */
static inline bool apply_stop(TriggerStops *stops, Side side, bool down, uint8_t *value)
{
    if (down) {
        stops->pressed[side] = true;
        stops->threshold[side] = *value;
        *value = UINT8_MAX;
        return false;
    }
    if (stops->pressed[side]) {
        if (*value > stops->threshold[side] + 50u)
            stops->pressed[side] = false;
        else {
            *value = 0;
            return false;
        }
    }
    return true;
}

RAM_CODE TriggerValues trigger_stops(TriggerStops *stops, bool left, uint8_t lt, bool right,
                                     uint8_t rt)
{
    TriggerValues result;
    result.lt_analog = apply_stop(stops, LEFT, left, &lt);
    result.lt = lt;
    result.rt_analog = apply_stop(stops, RIGHT, right, &rt);
    result.rt = rt;
    return result;
}
