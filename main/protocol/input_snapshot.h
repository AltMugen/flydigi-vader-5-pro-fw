#ifndef MAIN_INPUT_SNAPSHOT_H
#define MAIN_INPUT_SNAPSHOT_H

#include "base/frame.h"
#include <stdint.h>

/* Three reports of the factory image that a snapshot still carries, as the
 * host reads them. They follow the last inputs whose mapping was valid. */

typedef struct __attribute__((packed)) {
    uint16_t buttons; /* as mapped */
    int16_t sticks[4];
    uint8_t lt, rt;
} LegacyControls;

/* The rumble levels, MappedControls.left and right and then those of
 * Controls. */
typedef struct {
    uint8_t mapped_left, mapped_right, left, right;
} LegacyFeedback;

/* One change since the frame before, and the movement of the mouse. */
typedef struct __attribute__((packed)) {
    uint8_t device;  /* TransitionDevice; 0 when nothing changed */
    uint8_t pressed; /* else released */
    union {
        uint16_t usage; /* TRANSITION_CONSUMER and TRANSITION_SYSTEM */
        struct {
            uint8_t code, modifiers;
        } key;
        struct {
            uint8_t changed, held;
        } buttons;
    };
    int8_t dx, dy;
    uint8_t moved;
    uint8_t unused;
} LegacyKeyboard;

typedef enum {
    TRANSITION_KEY = 1,
    TRANSITION_MOUSE_BUTTON = 2,
    TRANSITION_CONSUMER = 3,
    TRANSITION_SYSTEM = 4
} TransitionDevice;

typedef struct {
    LegacyControls controls;
    LegacyFeedback feedback;
    LegacyKeyboard keyboard;
} LegacyReports;

_Static_assert(sizeof(LegacyControls) == 12 && sizeof(LegacyFeedback) == 4 &&
                   sizeof(LegacyKeyboard) == 8 && sizeof(LegacyReports) == 24,
               "legacy reports");

void save_inputs(const Inputs *inputs);
const Inputs *latest_inputs(void);
const Inputs *reported_inputs(void);
const LegacyReports *legacy_reports(void);

#endif
