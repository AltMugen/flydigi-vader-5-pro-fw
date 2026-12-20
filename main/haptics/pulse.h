#ifndef MAIN_PULSE_H
#define MAIN_PULSE_H

#include <stdint.h>

/* Pulse.type. Only PULSE_CUSTOM reads the other fields. */
typedef enum {
    PULSE_CUSTOM, /* the strengths, times and repeat count given */
    PULSE_CANCEL, /* stops the pulse that is playing */
    PULSE_LONG,
    PULSE_SHORT
} PulseType;

typedef struct {
    uint8_t type, left, right;
    uint16_t on_ms, off_ms;
    uint8_t repeat;
} Pulse;

void play_pulse(Pulse pulse);

#endif
