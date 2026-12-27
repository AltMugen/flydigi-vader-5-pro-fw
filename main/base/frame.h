#ifndef MAIN_FRAME_H
#define MAIN_FRAME_H

#include <stdint.h>

/* One pass of the controller's data, from the raw sample to what the
 * mapping produced. Input fills it, mapping and haptics transform it, the
 * protocol reports it. */

typedef struct {
    uint16_t lx, ly, rx, ry, lt, rt;
} RawAxes;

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
    uint8_t power, link, status, active, valid;
    CompanionFeedback feedback;
    uint8_t feedback_enabled;
} CompanionInput;

/* Where the switch on the back of the controller stands. */
typedef enum {
    SWITCH_UNREAD, /* between two positions, or not read yet */
    SWITCH_AT_DONGLE,
    SWITCH_AT_BLUETOOTH,
    SWITCH_AT_NS
} SwitchPosition;

typedef struct {
    uint8_t present : 1;
    uint8_t mode : 3; /* a SwitchPosition */
} Switches;

/* The EE 10 group bits are independent of USB report IDs. */
enum {
    GROUP_GAMEPAD = 1,
    MOUSE = 2,
    KEYBOARD = 4,
    CONSUMER_CONTROL = 8,
    SYSTEM_CONTROL = 16,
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

/* What the player does: the raw sample corrected, and then mapped. The mapping
 * runs only in the states that send mapped reports; in the others its fields
 * keep what it left last. */
typedef struct {
    /* From controls_sample(): the companion's buttons and the Home button. */
    Buttons buttons;
    uint8_t buttons_valid;
    /* From axes_update(): the sticks centered and scaled, the triggers 0 to 255
     * of their calibrated travel. */
    int16_t sticks[4];
    uint8_t lt, rt;
    uint8_t axes_valid;
    /* Flags: whether lt and rt are analog readings rather than a value
     * imposed by the digital stop at the end of the travel. */
    uint8_t lt_analog, rt_analog;
    /* From motion_update(). Valid once the gyro's bias is known. */
    int16_t gyro[3], accel[3];
    uint8_t imu_valid;
    /* From mapping_update(): the rumble of the source it chose, and the same
     * again when that is the host and not the companion. */
    uint8_t left, right, local_left, local_right;
    /* From mapping_update(); haptics_update() replaces mapped.lt and mapped.rt
     * while a trigger plays a program. */
    MappedControls mapped;
    KeyboardMouse keyboard;
} Controls;

/* What the board measured, before any calibration. scheduler_step() fills it
 * anew at the start of every pass, except in STATE_BOOT and STATE_READY. A
 * flag is clear until its first sample and stays set after it. The flags of
 * the same names in Controls speak of the corrected values there. */
typedef struct {
    /* From controls_sample(). process_inputs(), in the states that call it,
     * then smooths them in place and sets the flag. */
    RawAxes axes;
    uint8_t axes_valid;
    /* From imu_sample(), turned to the controller's axes. The gyro's bias is
     * still in them. */
    int16_t gyro[3], accel[3];
    uint8_t imu_valid;
} RawSample;

/* From sample_battery(), which process_inputs() calls. It measures once a
 * second. */
typedef struct {
    uint16_t mv;   /* at the last measurement */
    uint8_t step;  /* 0 to 10 on the voltage curve, at the last measurement */
    uint8_t level; /* 0 to 5; between measurements a copy of the stored one */
    uint8_t valid; /* it has been measured */
} BatteryReading;

/* The rumble the host asked for, 0 to 255 for each grip. A request writes the
 * levels as it comes in, and rumble_update() repeats them in every pass of the
 * protocol and ends them when no new request comes. The levels that arrive
 * through the display board are in CompanionInput. */
typedef struct {
    uint8_t left, right;
    /* Set by mapping_update(): the source it chose, these levels or the
     * display board's, has one other than 0. */
    uint8_t active;
    /* The levels of the two trigger motors, which CMD_VIBRATION gives apart
     * from the grips'. They count while direct is set, which a level other
     * than 0 does; without it a trigger that follows the rumble takes the
     * level of a grip. */
    uint8_t lt, rt;
    uint8_t direct;
} Feedback;

/* The scheduler keeps one across passes and hands it, or the group a step
 * needs, from step to step. protocol/input_snapshot.c saves copies of it for
 * the diagnostics. */
typedef struct {
    /* From display_poll(), before the sample. */
    CompanionInput companion;
    /* companion_reports_update() leaves a report here and sets the flag. The
     * next display_poll() takes it and clears the flag. */
    CompanionOutput output;
    uint8_t output_ready;
    Switches switches; /* from controls_sample() */
    RawSample raw;
    Feedback feedback;
    BatteryReading battery;
    Controls controls;
    /* The player did something in this pass, from activity_detect(). Cleared
     * at the start of every pass. */
    uint8_t changed;
    uint8_t sequence; /* counts the samples process_inputs() took; nothing reads it */
} Inputs;

_Static_assert(sizeof(CompanionOutput) == 24, "companion output report size");

#endif
