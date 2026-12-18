#ifndef MAIN_MAPPING_LAYER_H
#define MAIN_MAPPING_LAYER_H

#include "runtime.h"

enum {
    ON_HOLD, ON_TAP, ON_LONG_PRESS, ON_DOUBLE_PRESS, ON_PRESS, ON_RELEASE, ON_TOGGLE
};

enum {
    FEATURE_KEYS = 1, FEATURE_GESTURES = 2, FEATURE_TURBO = 4, FEATURE_LAYERS = 8,
    FEATURE_MACROS = 16, FEATURE_OUTPUT = 32, FEATURE_TRIGGERS = 64, FEATURE_STICKS = 128
};

typedef struct {
    uint8_t when;
    Action action;
} BindingAction;

typedef struct {
    uint8_t source, count;
    BindingAction bindings[5];
} Activator;

typedef struct {
    uint8_t edge : 1;
    uint8_t hold : 1;
    uint8_t gesture : 1;
    uint8_t toggle : 1;
    uint8_t long_press : 1;
    uint8_t double_press : 1;
    uint8_t consumed : 1;
} KeyFeatures;

typedef struct {
    uint8_t event;
    Action action;
    uint16_t time;
} MacroStep;

typedef struct {
    uint8_t id, mode;
    uint16_t interval;
    uint8_t count;
    MacroStep steps[32];
} Macro;

typedef struct {
    uint8_t low, high;
    Action action;
} TriggerZone;

typedef struct {
    uint8_t id, mode;
    uint16_t activator_count, macro_count;
    uint8_t shift_key;
    uint32_t mapped, consumed, hold, edge, gesture, toggle, special;
    uint32_t actions;
    uint8_t features, reserved[3];
    Activator activators[XMUL_MAX_ACTIVATORS];
    Macro macros[16];
    const Macro *macro_index[16];
    KeyFeatures keys[KEY_COUNT];
    uint8_t lt_enabled;
    const TriggerZone *lt;
    uint8_t lt_count, rt_enabled;
    const TriggerZone *rt;
    uint8_t rt_count, left_enabled;
    const uint8_t *left;
    uint8_t right_enabled;
    const uint8_t *right;
} MappingLayer;

_Static_assert(sizeof(Activator) == 27, "activator");
_Static_assert(sizeof(Macro) == 262, "macro sequence");
_Static_assert(sizeof(MappingLayer) == 5220, "active layer");

extern MappingLayer layer;
const MappingLayer *active_layer(const MappingConfig *config, const MappingRuntime *rt);

#endif
