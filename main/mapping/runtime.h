#ifndef MAIN_MAPPING_RUNTIME_H
#define MAIN_MAPPING_RUNTIME_H

#include <stdint.h>
#include "format.h"

enum { KEY_COUNT = 24, DIGITAL_KEYS = 22, KEY_LT = 22, KEY_RT = 23 };
enum { EDGE_IDLE, EDGE_PRESS, EDGE_DOWN, EDGE_RELEASE };
enum {
    GESTURE_IDLE, FIRST_PRESS, FIRST_DOWN, LONG_PRESS, LONG_DOWN,
    WAIT_SECOND, SINGLE_TAP, DOUBLE_PRESS, DOUBLE_DOWN, LONG_RELEASE, DOUBLE_RELEASE
};

typedef struct {
    int16_t sticks[4];
    uint32_t buttons;
    uint16_t lt, rt;
    int16_t gyro[3], accel[3];
    uint8_t left, right, local_left, local_right;
} MappingInput;

typedef struct {
    int16_t sticks[4];
    uint16_t buttons, lt, rt;
    uint8_t keys[10], key_count, modifiers;
    uint8_t mouse_buttons[8];
    int8_t dx, dy, wheel;
    uint8_t media;
    int8_t move_x, move_y, scroll;
    int8_t left_stick[2], right_stick[2];
    uint16_t left_trigger, right_trigger;
    uint16_t motion;
    uint8_t left, right, local_left, local_right;
    uint8_t keyboard, mouse, system, analog, reserved;
    uint8_t force_lx, force_rx, force_lt, force_rt;
} MappingResult;

typedef struct {
    uint8_t magic[4];
    uint32_t version;
    uint8_t slot_count, options[3];
    uint16_t hold_ms, double_ms;
    uint8_t policy[4];
    uint8_t layer_count;
    const uint8_t *data;
    uint32_t size;
    const uint8_t *layers[4];
} MappingConfig;

typedef struct {
    uint32_t since;
    uint8_t gesture, edge, down, latched;
} ButtonState;

typedef struct {
    uint8_t id, active;
    uint16_t elapsed;
    uint8_t stopping, source;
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
    uint8_t type, code, source;
    uint16_t delay, detail;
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

_Static_assert(sizeof(MappingInput) == 32, "engine input");
_Static_assert(sizeof(MappingResult) == 66, "engine output");
_Static_assert(sizeof(MappingConfig) == 48, "engine configuration");
_Static_assert(sizeof(MappingRuntime) == 776, "engine state");

extern MappingRuntime runtime;
extern MappingConfig mapping_config;

uint8_t button_down(const MappingInput *input, uint8_t key);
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
void init_zones(ZoneState *zones);
void reset_zones(ZoneState *zones);
void reset_gyro_mapping(void);
void clear_result(MappingResult *result);
int8_t mouse_delta(int16_t *sum, int8_t delta);
void hold_button(MappingRuntime *rt, uint8_t button);
void release_button(MappingRuntime *rt, uint8_t button);
void clear_buttons(MappingRuntime *rt);

#endif
