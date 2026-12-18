#include "triggers.h"
#include <string.h>

void trigger_guard_init(TriggerGuard *guard)
{
    if (guard)
        memset(guard, 0, sizeof *guard);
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

TriggerValues trigger_stops(TriggerStops *stops, uint8_t left, uint8_t lt, uint8_t right, uint8_t rt)
{
    TriggerValues result;
    result.left_analog = apply_stop(stops, 0, left, &lt);
    result.left = lt;
    result.right_analog = apply_stop(stops, 1, right, &rt);
    result.right = rt;
    return result;
}
