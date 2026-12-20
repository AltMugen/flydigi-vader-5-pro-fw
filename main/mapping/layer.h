#ifndef MAIN_MAPPING_LAYER_H
#define MAIN_MAPPING_LAYER_H

#include "mapping/action.h"
#include "mapping/format.h"
#include "mapping/pad_keys.h"
#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

enum { ON_HOLD, ON_TAP, ON_LONG_PRESS, ON_DOUBLE_PRESS, ON_PRESS, ON_RELEASE, ON_TOGGLE };

enum {
    FEATURE_KEYS = 1,
    FEATURE_GESTURES = 2,
    FEATURE_TURBO = 4,
    FEATURE_LAYERS = 8,
    FEATURE_MACROS = 16,
    FEATURE_OUTPUT = 32,
    FEATURE_TRIGGERS = 64,
    FEATURE_STICKS = 128
};

/* MappingLayer.actions: the kinds of action a layer binds. */
enum {
    BINDS_BUTTON = 1u << 0,
    BINDS_KEY = 1u << 1,
    BINDS_MOUSE = 1u << 2,
    BINDS_MEDIA = 1u << 3,
    BINDS_TURBO = 1u << 4,
    BINDS_LAYER = 1u << 5, /* ACTION_SHIFT or ACTION_LAYER */
    BINDS_MACRO = 1u << 6,
    BINDS_POINTER = 1u << 7, /* ACTION_MOVE or ACTION_SCROLL */
    BINDS_STICK = 1u << 8,
    BINDS_TRIGGER = 1u << 9,
    BINDS_MOTION = 1u << 10
};

typedef struct {
    uint8_t when;
    Action action;
} BindingAction;

typedef struct {
    uint8_t source, count;
    BindingAction bindings[XMUL_MAX_BINDINGS];
} Activator;

typedef union {
    uint8_t flags;
    struct {
        uint8_t edge : 1;
        uint8_t hold : 1;
        uint8_t gesture : 1;
        uint8_t toggle : 1;
        uint8_t long_press : 1;
        uint8_t double_press : 1;
        uint8_t consumed : 1;
    };
} KeyFeatures;

typedef struct {
    uint8_t event;
    Action action;
    uint16_t time;
} MacroStep;

typedef struct __attribute__((packed)) {
    uint8_t id, mode;
    uint16_t interval;
    uint8_t count, flags;
    MacroStep steps[XMUL_MAX_STEPS];
} Macro;

typedef struct {
    uint8_t low, high;
    Action action;
} TriggerZone;

/* The zones of one trigger. count is 0 when the layer gives it none. */
typedef struct {
    bool enabled;
    uint8_t count;
    TriggerZone zones[XMUL_MAX_TRIGGER_ZONES];
} TriggerZones;

typedef struct {
    uint8_t low, high, sector;
    Action action;
} StickZone;

/* The zones of one stick. count is 0 when the layer gives it none. */
typedef struct {
    bool enabled;
    uint8_t mode, count;
    StickZone zones[XMUL_STICK_ZONES];
} StickZones;

typedef struct {
    uint8_t id, mode;
    uint16_t activator_count, macro_count;
    uint8_t shift_key;
    uint32_t mapped, consumed;
    /* Kept from the factory image, unused: the loader fills these key masks
     * and nothing reads them. KeyFeatures carries the same per key. */
    uint32_t hold, edge, gesture, toggle, special;
    uint32_t actions;
    union {
        uint8_t features;
        struct {
            _Bool keys : 1, gestures : 1, turbo : 1, layers : 1;
            _Bool macros : 1, output : 1, triggers : 1, sticks : 1;
        } enabled;
    };
    Activator activators[XMUL_MAX_ACTIVATORS];
    Macro macros[XMUL_MAX_MACROS];
    const Macro *macro_index[XMUL_MAX_MACROS];
    KeyFeatures keys[KEY_COUNT];
    TriggerZones triggers[SIDES];
    StickZones sticks[SIDES];
} MappingLayer;

#endif
