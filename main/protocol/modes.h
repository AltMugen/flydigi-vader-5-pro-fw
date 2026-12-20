#ifndef MAIN_MODES_H
#define MAIN_MODES_H

#include "system/status.h"
#include <stdint.h>

typedef struct {
    uint8_t mode;
    uint8_t status;
} ModeChange;

enum { MODE_INVALID, MODE_SAME, MODE_CHANGED };

uint8_t normalize_mode(uint8_t mode);
ModeChange resolve_mode(uint8_t current, uint8_t requested);

/* The Bluetooth position keeps Flashplay when it is already selected. */
static inline int mode_for_switch(uint8_t position, uint8_t current)
{
    int target = current;

    switch (position) {
        case SWITCH_AT_DONGLE:
            target = CONNECTION_DONGLE;
            break;
        case SWITCH_AT_BLUETOOTH:
            target = current == CONNECTION_FLASHPLAY ? CONNECTION_FLASHPLAY : CONNECTION_BLUETOOTH;
            break;
        case SWITCH_AT_NS:
            target = CONNECTION_SWITCH;
            break;
        default:
            break;
    }

    return target;
}

#endif
