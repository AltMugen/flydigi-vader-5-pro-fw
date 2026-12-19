#ifndef MAIN_INPUTS_H
#define MAIN_INPUTS_H

#include "system/board.h"

typedef union {
    uint32_t mask;
    uint8_t bytes[4];
    struct {
        uint32_t up : 1, right : 1, down : 1, left : 1;
        uint32_t a : 1, b : 1, select : 1, x : 1;
        uint32_t y : 1, start : 1, lb : 1, rb : 1;
        uint32_t lt : 1, rt : 1, ls : 1, rs : 1;
        uint32_t c : 1, z : 1, m1 : 1, m2 : 1, m3 : 1, m4 : 1, m5 : 1, m6 : 1;
        uint32_t menu : 1, mode : 1, back : 1, home : 1;
        uint32_t key_w : 1, key_a : 1, key_s : 1, key_d : 1;
    };
} Buttons;

/* 24-byte report sent to the companion. IMU samples are little endian. */
typedef struct {
    uint8_t percent, axes[4], buttons[4], reserved;
    int16_t gyro[3], accel[3];
    uint8_t lt, rt;
} CompanionOutput;

typedef struct {
    uint8_t left, right;
} CompanionFeedback;

typedef struct {
    uint8_t buttons[4];
    uint8_t power, link, status, charging, valid;
    CompanionFeedback feedback;
    uint8_t feedback_enabled;
} CompanionInput;

typedef struct {
    uint8_t present : 1;
    uint8_t mode : 3;
} Switches;

/* The EE 10 group bits are independent of USB report IDs. */
enum {
    GROUP_GAMEPAD = 1, MOUSE = 2, KEYBOARD = 4, CONSUMER_CONTROL = 8, SYSTEM_CONTROL = 16,
    GROUP_DESKTOP = MOUSE | KEYBOARD | CONSUMER_CONTROL | SYSTEM_CONTROL
};

typedef struct {
    uint8_t flags, modifiers, keys[3], mouse_buttons;
    int16_t dx, dy;
    int8_t wheel;
    uint8_t consumer_keys;
    union {
        uint16_t system_keys;
        uint8_t system_bytes[2];
    };
} KeyboardMouse;

typedef struct {
    uint16_t buttons;
    int16_t sticks[4];
    uint8_t lt, rt;
    uint8_t left, right, status[2], valid;
} MappedControls;

typedef struct {
    Buttons buttons;
    uint8_t buttons_valid;
    int16_t sticks[4];
    uint8_t lt, rt;
    uint8_t axes_valid;
    int16_t gyro[3], accel[3];
    uint8_t imu_valid;
    uint8_t left, right, local_left, local_right;
    MappedControls mapped;
    KeyboardMouse keyboard;
} Controls;

typedef struct {
    CompanionInput companion;
    CompanionOutput output;
    uint8_t output_ready;
    Switches switches;
    uint8_t left_analog, right_analog;
    RawAxes axes;
    uint8_t axes_valid;
    int16_t gyro[3];
    int16_t accel[3];
    uint8_t imu_valid;
    uint8_t feedback_left, feedback_right, feedback_active;
    uint8_t battery_level, battery_valid;
    uint16_t battery_mv;
    uint8_t battery_step;
    Controls controls;
    uint8_t changed, sequence;
} Inputs;

_Static_assert(sizeof(CompanionOutput) == 24, "companion output report size");
_Static_assert(sizeof(Inputs) == 148, "input snapshot size");

void controls_init(void);
void controls_sample(Inputs *inputs);
void clear_overrides(void);
void override_controls(uint8_t flags, const uint8_t *values, uint8_t size);
void input_filters_init(void);
void process_inputs(Inputs *inputs);
void override_battery(uint16_t mv, uint8_t enabled);
uint8_t stable_mode(void);
uint8_t mode_changes(void);
int imu_init(void);
void imu_sample(Inputs *inputs);

void calibration_update(uint16_t elapsed, Inputs *inputs);
void shortcuts_update(uint32_t elapsed, Inputs *inputs);
void mapping_update(uint16_t elapsed, Inputs *inputs);
void test_update(uint16_t elapsed, Inputs *inputs);
void save_inputs(const Inputs *inputs);

#endif
