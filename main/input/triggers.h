#ifndef MAIN_TRIGGERS_H
#define MAIN_TRIGGERS_H

#include <stdint.h>

typedef struct {
    uint8_t held[2];
    uint16_t timeout[2];
} TriggerGuard;

typedef struct {
    uint8_t pressed[2];
    uint8_t threshold[2];
} TriggerStops;

typedef struct {
    uint8_t left_analog, left, right_analog, right;
} TriggerValues;

void trigger_guard_init(TriggerGuard *guard);
void trigger_guard_update(TriggerGuard *guard, const int16_t *axes, uint8_t lt, uint8_t rt,
                          uint8_t left_analog, uint8_t right_analog, uint16_t ms, uint8_t *idle);
void trigger_stops_init(TriggerStops *stops);
TriggerValues trigger_stops(TriggerStops *stops, uint8_t left, uint8_t lt, uint8_t right,
                            uint8_t rt);

#endif
