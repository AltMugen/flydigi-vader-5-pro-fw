#ifndef MAIN_MAPPING_RUNTIME_STATE_H
#define MAIN_MAPPING_RUNTIME_STATE_H

#include "mapping/engine_io.h"
#include "mapping/format.h"
#include "mapping/pad_keys.h"
#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t version;
    uint16_t double_ms;
    uint8_t layer_count;
    uint32_t size;                          /* of the bytes in use in blob */
    const uint8_t *layers[XMUL_MAX_LAYERS]; /* in blob; NULL past the last one */
    uint8_t blob[MAPPING_PAYLOAD];          /* a copy of the payload up to the last layer's end */
} MappingConfig;

/* A macro or a turbo stays on while any of its owners holds it. An owner is
 * one bit of the 64-bit `owners` mask: the keys come first, then the zones of
 * each trigger, then the zones of each stick. A source at or past OWNER_LIMIT
 * is not counted. */
typedef enum {
    OWNER_KEYS = 0,
    OWNER_LEFT_TRIGGER = KEY_COUNT,
    OWNER_RIGHT_TRIGGER = OWNER_LEFT_TRIGGER + 4,
    OWNER_LEFT_STICK = OWNER_RIGHT_TRIGGER + 4,
    OWNER_RIGHT_STICK = OWNER_LEFT_STICK + 8,
    OWNER_LIMIT = 64
} OwnerBase;

/* ButtonState.edge. PRESS and RELEASE each last one sample, so a binding sees
 * every change exactly once. */
typedef enum { EDGE_IDLE, EDGE_PRESS, EDGE_DOWN, EDGE_RELEASE } Edge;

/* ButtonState.gesture: where a key is between a tap, a long press and a double
 * press. The states that a binding acts on (LONG_PRESS, SINGLE_TAP,
 * DOUBLE_PRESS and the two releases) each last one sample. */
typedef enum {
    GESTURE_IDLE,
    FIRST_PRESS,
    FIRST_DOWN,
    LONG_PRESS,
    LONG_DOWN,
    WAIT_SECOND, /* released once, the double-press window is still open */
    SINGLE_TAP,
    DOUBLE_PRESS,
    DOUBLE_DOWN,
    LONG_RELEASE,
    DOUBLE_RELEASE
} Gesture;

typedef struct {
    uint32_t since; /* when the current press or gesture began */
    Gesture gesture;
    Edge edge;
    bool down;    /* the key as sampled */
    bool latched; /* a toggle binding is on */
} ButtonState;

/* How many macros play at once. One started while every player is busy is
 * dropped. */
enum { MACRO_PLAYERS = 4 };

/* MacroPlayer.active. START is the sample on which the macro was started. */
typedef enum { PLAYER_IDLE, PLAYER_START, PLAYER_RUNNING, PLAYER_DELAY } PlayerState;

typedef struct {
    uint8_t id;
    PlayerState active;
    uint16_t elapsed;
    bool stopping;
    uint8_t source;
    uint32_t held;
    uint64_t owners;
    uint8_t next;
} MacroPlayer;

/* Turbo.phase: the button is down for one interval and up for the next. */
typedef enum { TURBO_IDLE, TURBO_DOWN, TURBO_UP } TurboPhase;

typedef struct {
    uint8_t button;
    TurboPhase phase;
    uint16_t remaining;
    uint64_t owners;
    uint16_t interval;
} Turbo;

typedef struct {
    uint8_t type, code, source;
    uint16_t delay;
    uint8_t action, value;
} ActionEvent;

typedef struct {
    ActionEvent items[32];
    uint8_t count;
} ActionQueue;

typedef struct {
    uint16_t triggers[2], sticks[2];
    uint8_t trigger_active[2];
    uint16_t stick_active[2];
} ZoneState;

typedef struct {
    ButtonState keys[KEY_COUNT];
    uint8_t holds[KEY_COUNT];
    uint32_t held, buttons, changed, pending;
    MacroPlayer players[MACRO_PLAYERS];
    Turbo turbo[2];
    ActionQueue events;
    HeldOutputs outputs; /* what the bindings hold; merge_actions() copies it into the frame */
    uint8_t key_refs[10], modifier_refs[8];
    int16_t mouse_x, mouse_y;
    ZoneState zones;
    uint32_t time;
    /* Each analog trigger as a key: down from its press threshold until it
     * falls to the release threshold. button_mask() and button_down() update
     * it from the sample they are given. */
    bool trigger_down[SIDES];
} MappingRuntime;

#endif
