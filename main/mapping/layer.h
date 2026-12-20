#ifndef MAIN_MAPPING_LAYER_H
#define MAIN_MAPPING_LAYER_H

#include "runtime.h"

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

typedef struct {
    uint8_t when;
    Action action;
} BindingAction;

typedef struct {
    uint8_t source, count;
    BindingAction bindings[5];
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
    MacroStep steps[32];
} Macro;

typedef struct {
    uint8_t low, high;
    Action action;
} TriggerZone;

typedef struct {
    uint8_t low, high, sector;
    Action action;
} StickZone;

typedef struct {
    uint8_t mode, count;
    StickZone zones[8];
} StickZones;

typedef struct {
    uint8_t id, mode;
    uint16_t activator_count, macro_count;
    uint8_t shift_key;
    uint32_t mapped, consumed, hold, edge, gesture, toggle, special;
    uint32_t actions;
    union {
        uint8_t features;
        struct {
            _Bool keys : 1, gestures : 1, turbo : 1, layers : 1;
            _Bool macros : 1, output : 1, triggers : 1, sticks : 1;
        } enabled;
    };
    uint8_t reserved[3];
    Activator activators[XMUL_MAX_ACTIVATORS];
    Macro macros[16];
    const Macro *macro_index[16];
    KeyFeatures keys[KEY_COUNT];
    uint8_t lt_enabled;
    const TriggerZone *lt;
    uint8_t lt_count, rt_enabled;
    const TriggerZone *rt;
    uint8_t rt_count, left_enabled;
    const StickZones *left;
    uint8_t right_enabled;
    const StickZones *right;
} MappingLayer;

_Static_assert(sizeof(Activator) == 27, "activator");
_Static_assert(sizeof(MacroStep) == 8, "macro step");
_Static_assert(sizeof(Macro) == 262, "macro sequence");
_Static_assert(sizeof(MappingLayer) == 5220, "active layer");

static inline void update_pending(MappingRuntime *rt, uint8_t source, const ButtonState *state)
{
    if (!state->down && !(state->gesture || state->edge || state->latched))
        rt->pending &= ~(1u << source);
    else
        rt->pending |= (1u << source);
}

extern MappingLayer layer;
int load_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size, uint32_t version,
                       uint8_t layers);
int check_config(const uint8_t *data, uint32_t size);
int validate_actions(const uint8_t *data, uint32_t size);
int select_layer(uint8_t id);
void index_modifiers(void);
void index_layer(const Action *action);
const TriggerZone *index_triggers(const uint8_t *data, uint8_t count, uint8_t width);
/* One handler per activator kind. Each queues the actions its key state calls for. */
void handle_edge(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                 ButtonState *state, ActionQueue *queue, uint16_t elapsed);
void handle_gesture(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                    ButtonState *state, ActionQueue *queue, uint16_t elapsed);
void handle_toggle(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                   ButtonState *state, ActionQueue *queue, uint16_t elapsed);
void handle_hold(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                 ButtonState *state, ActionQueue *queue, uint16_t elapsed);
void reset_actions(const MappingConfig *config, MappingRuntime *rt, MappingResult *out,
                   ActionQueue *queue, uint8_t keep_down);
int switch_layer(const MappingConfig *config, MappingRuntime *rt, ActionQueue *queue,
                 const MappingInput *input, MappingResult *out);
const MappingLayer *active_layer(const MappingConfig *config, const MappingRuntime *rt);

#endif
