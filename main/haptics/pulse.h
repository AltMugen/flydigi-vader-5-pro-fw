#ifndef MAIN_PULSE_H
#define MAIN_PULSE_H

#include <stdint.h>

typedef struct {
    uint8_t type, left, right;
    uint16_t on_ms, off_ms;
    uint8_t repeat;
} Pulse;

void play_pulse(Pulse pulse);

#endif
