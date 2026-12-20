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
    RemapKind kind;
    uint8_t from, to; /* keys of a local mapping; to is a direction for REMAP_STICK */
} RemapEvent;

typedef void (*RemapSink)(const RemapEvent *event);

/* The gesture in progress. A key is a key of a local mapping, or UINT8_MAX
 * for none. Only remap_update() changes it; remap_init() forgets it. */
typedef struct {
    uint8_t source, target; /* the pair being held */
    uint8_t candidate;      /* the extra button picked while Mode stays held */
    /* The direction the candidate is held with: one of the eight, 254 for
     * none, or UINT8_MAX before the first look at the sticks. */
    uint8_t direction;
    uint32_t held_ms; /* how long the pair or the direction has been held */
    uint16_t gap_ms;  /* how long the target has been let go */
    bool applied;     /* the hold was reported; wait for the release */
} RemapGesture;

typedef struct {
    RemapGesture gesture;
    /* The extra button that was last reported as ignored while local mapping
     * is off. It outlives remap_init() and clears when Mode is let go. */
    uint8_t ignored;
} RemapState;

void remap_init(void);
/* buttons is NULL when there is no valid sample; valid says whether sticks
 * holds one. */
bool remap_update(const Buttons *buttons, const int16_t sticks[4], bool valid, int elapsed,
                  bool enabled, RemapSink on_remap);

#endif
