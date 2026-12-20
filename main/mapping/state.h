#ifndef MAIN_MAPPING_STATE_H
#define MAIN_MAPPING_STATE_H

#include "mapping/format.h"
#include "mapping/io.h"
#include "mapping/keys.h"
#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

/* magic, options, policy and hold_ms are kept from the factory image, unused:
 * the loader copies them from the XMUL header and nothing reads them. */
typedef struct {
    uint8_t magic[4];
    uint32_t version;
    uint8_t slot_count, options[3];
    uint16_t hold_ms, double_ms;
    uint8_t policy[4];
    uint8_t layer_count;
    uintptr_t address;
    uint32_t size;
    const uint8_t *layers[XMUL_MAX_LAYERS];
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

typedef struct {
    uint32_t since;  /* when the current press or gesture began */
    uint8_t gesture; /* a Gesture from buttons.h */
    uint8_t edge;    /* an Edge from buttons.h */
    uint8_t down;    /* the key as sampled */
    uint8_t latched; /* a toggle binding is on */
} ButtonState;

typedef struct {
    uint8_t id;
    uint8_t active; /* a PlayerState from macros.c */
    uint16_t elapsed;
    _Bool stopping;
    uint8_t source;
    uint32_t held;
    uint64_t owners;
    uint8_t next;
} MacroPlayer;

typedef struct {
    uint8_t button;
    uint8_t phase; /* a TurboPhase from turbo.c */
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
    MacroPlayer players[4];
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
