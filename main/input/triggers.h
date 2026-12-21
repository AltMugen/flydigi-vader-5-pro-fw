#ifndef MAIN_TRIGGERS_H
#define MAIN_TRIGGERS_H

#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

/* Keeps the stick centers from following the sticks while a trigger is
 * pulled, and for a second after it is let go. */
typedef struct {
    bool held[SIDES];        /* the trigger is pulled, or was within the timeout */
    uint16_t timeout[SIDES]; /* ms left until a released trigger counts as idle */
} TriggerGuard;

/* The digital stop at the end of each trigger's travel. */
typedef struct {
    bool pressed[SIDES];      /* the stop is down, or travel has not yet left it */
    uint8_t threshold[SIDES]; /* the analog reading when the stop went down */
} TriggerStops;

/* Each trigger's position, and whether it is an analog reading and not one
 * the stop has replaced. */
typedef struct {
    bool lt_analog;
    uint8_t lt;
    bool rt_analog;
    uint8_t rt;
} TriggerValues;

void trigger_guard_init(TriggerGuard *guard);
void trigger_guard_update(TriggerGuard *guard, const int16_t *axes, uint8_t lt, uint8_t rt,
                          bool lt_analog, bool rt_analog, uint16_t ms, bool *idle);
void trigger_stops_init(TriggerStops *stops);
TriggerValues trigger_stops(TriggerStops *stops, bool left, uint8_t lt, bool right, uint8_t rt);

#endif
