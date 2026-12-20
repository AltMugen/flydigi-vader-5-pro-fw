#ifndef MAIN_MAPPING_RUNTIME_H
#define MAIN_MAPPING_RUNTIME_H

#include <stdint.h>
#include "format.h"

/* The keys a mapping can bind, in the order XMUL numbers them. An output
 * button action names one of the first GAMEPAD_KEYS; the triggers are keys
 * once they pass their threshold. */
enum {
    PAD_A,
    PAD_B,
    PAD_X,
    PAD_Y,
    PAD_LB,
    PAD_RB,
    PAD_SELECT,
    PAD_START,
    PAD_LS,
    PAD_RS,
    PAD_DPAD_UP,
    PAD_DPAD_DOWN,
    PAD_DPAD_LEFT,
    PAD_DPAD_RIGHT,
    PAD_C,
    PAD_Z,
    PAD_M1,
    PAD_M2,
    PAD_M3,
    PAD_M4,
    PAD_M5,
    PAD_M6,
    PAD_LT,
    PAD_RT,
    KEY_COUNT,
    GAMEPAD_KEYS = PAD_C,
    DIGITAL_KEYS = PAD_LT
};
enum { EDGE_IDLE, EDGE_PRESS, EDGE_DOWN, EDGE_RELEASE };
enum {
    GESTURE_IDLE,
    FIRST_PRESS,
    FIRST_DOWN,
    LONG_PRESS,
    LONG_DOWN,
    WAIT_SECOND,
    SINGLE_TAP,
    DOUBLE_PRESS,
    DOUBLE_DOWN,
    LONG_RELEASE,
    DOUBLE_RELEASE
};

typedef struct {
    int16_t sticks[4];
    uint32_t buttons;
    uint16_t lt, rt;
    int16_t gyro[3], accel[3];
    uint8_t left, right, local_left, local_right;
} MappingInput;

typedef struct {
    uint8_t keys[10], count, modifiers;
} KeyboardResult;

typedef struct {
    union {
        _Bool buttons[8];
        uint8_t raw_buttons[8];
    };
    int8_t dx, dy, wheel;
} MouseResult;

typedef struct {
    uint8_t code;
} MediaResult;

typedef struct {
    int8_t move_x, move_y, scroll;
    int8_t left_stick[2], right_stick[2];
    uint16_t left_trigger, right_trigger;
    uint8_t motion[2];
} AnalogResult;

typedef struct {
    uint8_t left, right, local_left, local_right;
} FeedbackResult;

typedef struct {
    int16_t sticks[4];
    uint16_t buttons, lt, rt;
    KeyboardResult keyboard;
    MouseResult mouse;
    MediaResult media;
    AnalogResult analog;
    FeedbackResult feedback;
    _Bool has_keyboard, has_mouse, has_media, has_analog, has_feedback;
    _Bool force_left, force_right, force_lt, force_rt;
} MappingResult;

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

typedef struct {
    uint32_t since;
    uint8_t gesture, edge, down, latched;
} ButtonState;

typedef struct {
    uint8_t id, active;
    uint16_t elapsed;
    _Bool stopping;
    uint8_t source;
    uint32_t held;
    uint64_t owners;
    uint8_t next;
} MacroPlayer;

typedef struct {
    uint8_t button, phase;
    uint16_t remaining;
    uint64_t owners;
    uint16_t interval;
} Turbo;

typedef struct {
    uint8_t type;
    union {
        struct {
            uint8_t code, value, extra;
        };
        struct {
            uint8_t keycode, modifiers;
        };
        struct {
            int8_t x, y;
        };
        uint8_t target;
    };
} Action;

_Static_assert(sizeof(Action) == 4, "mapping action");

enum {
    EVENT_PRESS = 1,
    EVENT_RELEASE = 2,
    EVENT_END_ACTION = 3,
    EVENT_START_MACRO = 10,
    EVENT_STOP_MACRO = 11,
    EVENT_SHIFT = 20,
    EVENT_LAYER = 21
};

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
    MappingResult result;
    uint8_t key_refs[10], modifier_refs[8];
    int16_t mouse_x, mouse_y;
    ZoneState zones;
    uint32_t time;
} MappingRuntime;

static inline uint16_t expand_trigger(uint8_t value)
{
    return value == UINT8_MAX ? 1023 : value << 2;
}

extern MappingRuntime runtime;
extern MappingConfig mapping_config;

int engine_step(const MappingInput *input, MappingResult *out, uint16_t elapsed);
void clear_layer(void);
int load_mapping(MappingConfig *config, const uint8_t *data, uint32_t size);
int curves_init(void);
int gyro_mapped(void);
void merge_actions(MappingRuntime *rt, MappingResult *out);
void sample_keys(const MappingInput *input);
void apply_curves(const MappingInput *input, MappingResult *out, uint32_t elapsed);
int process_curves(const MappingInput *input, MappingResult *out, uint32_t elapsed);
void process_actions(const MappingInput *input, MappingResult *out, uint16_t elapsed);
void mask_axes(MappingResult *out);
void map_gyro(const MappingInput *input, MappingResult *out, uint32_t elapsed);

_Bool button_down(const MappingInput *input, uint8_t key);
uint32_t button_mask(const MappingInput *input);
void runtime_init(MappingRuntime *rt);
void runtime_clear(MappingRuntime *rt);
void runtime_reset(MappingRuntime *rt);
void reset_button(ButtonState *button);
uint8_t button_edge(const ButtonState *button, uint8_t edge);
void reset_buttons(const MappingConfig *config, MappingRuntime *rt);
int update_edge(ButtonState *button, uint32_t time);
int update_gesture(const MappingConfig *config, ButtonState *button, uint8_t key, uint32_t time);
int update_buttons(const MappingConfig *config, MappingRuntime *rt, uint32_t time);

void compact_events(ActionQueue *queue);
void events_init(ActionQueue *queue);
int add_event(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source);
int append_event(ActionQueue *queue, const ActionEvent *event);
void clear_events(ActionQueue *queue);
int schedule_action(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source, uint16_t delay);
void clear_layer_events(ActionQueue *queue);
void execute_mappings(const MappingConfig *config, MappingRuntime *rt, const MappingInput *input,
                      ActionQueue *queue, uint16_t elapsed);
void run_events(ActionQueue *queue, MappingRuntime *rt, MappingResult *out, uint32_t elapsed);
int press_action(MappingRuntime *rt, const Action *action);
int release_action(MappingRuntime *rt, const Action *action);
int press_macro_action(MappingRuntime *rt, const Action *action);
int release_macro_action(MappingRuntime *rt, const Action *action);
void activate_action(const MappingConfig *config, MappingRuntime *rt, const Action *action,
                     ActionQueue *queue, uint8_t source, _Bool pulse, uint16_t elapsed);
void deactivate_action(const MappingConfig *config, MappingRuntime *rt, const Action *action,
                       ActionQueue *queue, uint8_t source);
void start_turbo(uint8_t key, uint16_t interval, MappingRuntime *rt);
void clear_turbo(MappingRuntime *rt);
void run_turbo(MappingRuntime *rt, uint32_t elapsed);
void add_turbo_owner(uint8_t key, uint16_t interval, MappingRuntime *rt, uint8_t source);
void remove_turbo_owner(uint8_t key, MappingRuntime *rt, uint8_t source);
void reset_macros(const MappingConfig *config, MappingRuntime *rt);
void run_macros(const MappingConfig *config, MappingRuntime *rt, MappingResult *out,
                uint32_t elapsed);
void stop_macro(const MappingConfig *config, MappingRuntime *rt, uint8_t id);
void start_macro(const MappingConfig *config, MappingRuntime *rt, uint8_t id, uint8_t source);
void remove_macro_owner(const MappingConfig *config, MappingRuntime *rt, uint8_t id,
                        uint8_t source);
void init_zones(ZoneState *zones);
void reset_zones(ZoneState *zones);
void reset_gyro_mapping(void);
void clear_result(MappingResult *result);
int8_t mouse_delta(int16_t *sum, int8_t delta);
void hold_button(MappingRuntime *rt, uint8_t button);
void release_button(MappingRuntime *rt, uint8_t button);
void clear_buttons(MappingRuntime *rt);

#endif
