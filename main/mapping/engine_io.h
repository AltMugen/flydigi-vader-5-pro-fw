#ifndef MAIN_MAPPING_ENGINE_IO_H
#define MAIN_MAPPING_ENGINE_IO_H

#include <stdbool.h>
#include <stdint.h>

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
        bool buttons[8];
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

/* What goes out besides the gamepad buttons and axes: keys, the mouse, a
 * media key, analog overrides and feedback. Each has_ flag says its part is in
 * use, each force_ flag that the override replaces the measured axis. The
 * runtime keeps one of these for what the bindings hold from sample to
 * sample, and every frame carries one. */
typedef struct {
    KeyboardResult keyboard;
    MouseResult mouse;
    MediaResult media;
    AnalogResult analog;
    FeedbackResult feedback;
    bool has_keyboard, has_mouse, has_media, has_analog, has_feedback;
    bool force_left, force_right, force_lt, force_rt;
} HeldOutputs;

/* What one sample produces: the gamepad's axes and buttons, and in extra what
 * the curves made of the motion and what the merge copied from the runtime's
 * held outputs. */
typedef struct {
    int16_t sticks[4];
    uint16_t buttons, lt, rt;
    HeldOutputs extra;
} FrameResult;

#endif
