#ifndef MAIN_REMAP_H
#define MAIN_REMAP_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* The key of a local mapping for a GP_ button, or UINT8_MAX when it has none. */
uint8_t shortcut_button(uint8_t button);

/* The keys a local mapping can name: the standard ones, then the extra ones. */
enum { STANDARD_KEYS = 14, LOCAL_KEYS = 22 };

/* Local remapping: Mode held with an extra button and a target. A binding is
 * reported once the hold is complete; the other kinds only trace progress. */
typedef enum {
    REMAP_IGNORED,   /* local mapping is off */
    REMAP_CANDIDATE, /* an extra button was picked */
    REMAP_HOLD,      /* a pair is being held */
    REMAP_BUTTON,    /* bind the extra button to a key */
    REMAP_STICK,     /* bind the extra button to a stick direction */
} RemapKind;

typedef struct {
    uint8_t kind, from, to;
} RemapEvent;

typedef void (*RemapSink)(const RemapEvent *event);

void remap_init(void);
uint8_t remap_update(const Buttons *buttons, const int16_t sticks[4], uint8_t valid, int elapsed,
                     bool enabled, RemapSink on_remap);

#endif
