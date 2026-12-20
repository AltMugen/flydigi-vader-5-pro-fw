#include "engine.h"
#include "runtime.h"
#include "input/buttons.h"
#include <stdbool.h>

static uint8_t last_modifiers, last_keys[3], last_mouse, last_system;
static uint8_t last_media = UINT8_MAX;

static inline int pending_release(void)
{
    if (last_modifiers || last_keys[0] || last_keys[1] || last_keys[2] || last_mouse)
        return 1;
    return last_media != UINT8_MAX;
}

static inline bool previous_keys(void)
{
    return last_modifiers || last_keys[0] || last_keys[1] || last_keys[2];
}

static inline uint32_t map_buttons(uint32_t raw)
{
    static const uint8_t buttons[DIGITAL_KEYS] = {
        [PAD_A] = GP_A,
        [PAD_B] = GP_B,
        [PAD_X] = GP_X,
        [PAD_Y] = GP_Y,
        [PAD_LB] = GP_LB,
        [PAD_RB] = GP_RB,
        [PAD_SELECT] = GP_SELECT,
        [PAD_START] = GP_START,
        [PAD_LS] = GP_THL,
        [PAD_RS] = GP_THR,
        [PAD_DPAD_UP] = GP_DPAD_UP,
        [PAD_DPAD_DOWN] = GP_DPAD_DOWN,
        [PAD_DPAD_LEFT] = GP_DPAD_LEFT,
        [PAD_DPAD_RIGHT] = GP_DPAD_RIGHT,
        [PAD_C] = GP_C,
        [PAD_Z] = GP_Z,
        [PAD_M1] = GP_M1,
        [PAD_M2] = GP_M2,
        [PAD_M3] = GP_M3,
        [PAD_M4] = GP_M4,
        [PAD_M5] = GP_M5,
        [PAD_M6] = GP_M6,
    };
    uint32_t mask = 0;

    for (unsigned key = 0; key < DIGITAL_KEYS; ++key)
        mask |= ((raw >> buttons[key]) & 1u) << key;
    return mask;
}

static inline int8_t clip_wheel(int wheel)
{
    if (wheel > INT8_MAX)
        return INT8_MAX;
    if (wheel < INT8_MIN)
        return INT8_MIN;
    return (int8_t)wheel;
}

static inline uint8_t mouse_buttons(const uint8_t *buttons)
{
    uint8_t mask = 0;
    for (unsigned i = 0; i < 5; ++i) {
        if (buttons[i])
            mask |= 1u << i;
    }

    /* Some actions put a single packed mask in the first byte. */
    if (mask == 1 && buttons[0] > 1 && !buttons[1] && !buttons[2] && !buttons[3] && !buttons[4])
        mask = buttons[0] & 31;
    return mask;
}

static inline uint16_t system_code(uint8_t code)
{
    if (code >= 100 && code <= 112)
        return 1u << (code - 100);
    if (code >= 8 && code <= 12)
        return 1u << code;
    return 0;
}

static inline uint8_t media_report(KeyboardMouse *out, const MappingResult *result)
{
    uint8_t flags = 0;
    uint8_t current = UINT8_MAX;
    bool system_group = false;
    bool active = false;
    uint8_t code = result->media.code;

    if (result->has_media && code != UINT8_MAX) {
        if (code < 8) {
            uint8_t key = 1u << code;
            if (key) {
                out->consumer_keys = key;
                current = code;
                active = true;
                flags |= CONSUMER_CONTROL;
            }
        } else {
            uint16_t key = system_code(code);
            if (key) {
                out->system_keys = key;
                current = code;
                active = true;
                system_group = true;
                flags |= SYSTEM_CONTROL;
            }
        }
    }

    /* A release goes to the same report as the preceding press. */
    if (!active && last_media != UINT8_MAX) {
        if (last_system)
            flags |= SYSTEM_CONTROL;
        else
            flags |= CONSUMER_CONTROL;
    }
    last_media = current;
    last_system = system_group;
    return flags;
}

static inline void make_reports(KeyboardMouse *out, const MappingResult *result)
{
    uint8_t flags = 0;
    bool has_keyboard = result->has_keyboard;
    bool has_mouse = result->has_mouse;
    bool has_media = result->has_media;
    bool has_analog = result->has_analog;

    if (has_keyboard || has_mouse || has_media || has_analog || pending_release()) {
        out->flags = 0;
        out->modifiers = 0;
        out->keys[0] = 0;
        out->keys[1] = 0;
        out->keys[2] = 0;
        out->mouse_buttons = 0;
        out->dx = 0;
        out->dy = 0;
        out->wheel = 0;
        out->consumer_keys = 0;
        out->system_keys = 0;

        uint8_t modifiers = 0;
        uint8_t keys[3] = {0, 0, 0};
        if (has_keyboard) {
            modifiers = result->keyboard.modifiers;
            for (uint8_t i = 0; i < 3 && i < result->keyboard.count; ++i)
                keys[i] = result->keyboard.keys[i];
        }
        if (previous_keys() || has_keyboard) {
            flags |= KEYBOARD;
            out->modifiers = modifiers;
            out->keys[0] = keys[0];
            out->keys[1] = keys[1];
            out->keys[2] = keys[2];
            last_modifiers = modifiers;
            last_keys[0] = keys[0];
            last_keys[1] = keys[1];
            last_keys[2] = keys[2];
        }

        uint8_t buttons = mouse_buttons(result->mouse.raw_buttons);
        out->mouse_buttons = buttons;
        int dx = 0, dy = 0, wheel = 0;
        if (has_mouse && (result->mouse.dx || result->mouse.dy || result->mouse.wheel)) {
            dx = (int)result->mouse.dx;
            dy = (int)result->mouse.dy;
            wheel = (int)result->mouse.wheel;
        }
        if (has_analog &&
            (result->analog.move_x || result->analog.move_y || result->analog.scroll)) {
            dx += result->analog.move_x;
            dy += result->analog.move_y;
            wheel += result->analog.scroll;
        }
        if (buttons || last_mouse || dx || dy || wheel) {
            flags |= MOUSE;
            out->dx = (int16_t)dx;
            out->dy = (int16_t)dy;
            out->wheel = clip_wheel(wheel);
        }
        last_mouse = buttons;
        flags |= media_report(out, result);
    }
    out->flags = flags;
}

int engine_process(MappingFrame *frame, uint16_t elapsed)
{
    if (!frame)
        return 2;
    if (!elapsed)
        elapsed = 1;

    MappingInput input;
    input.buttons = map_buttons(frame->buttons);
    if (frame->axes_valid) {
        input.sticks[0] = frame->sticks[0];
        input.sticks[1] = frame->sticks[1];
        input.sticks[2] = frame->sticks[2];
        input.sticks[3] = frame->sticks[3];
        input.lt = frame->lt;
        input.rt = frame->rt;
    } else {
        input.sticks[0] = input.sticks[1] = input.sticks[2] = input.sticks[3] = 0;
        input.lt = input.rt = 0;
    }

    if (frame->imu_valid) {
        input.gyro[0] = frame->gyro[0];
        input.gyro[1] = frame->gyro[1];
        input.gyro[2] = frame->gyro[2];
        input.accel[0] = frame->accel[0];
        input.accel[1] = frame->accel[1];
        input.accel[2] = frame->accel[2];
    } else {
        input.gyro[0] = input.gyro[1] = input.gyro[2] = 0;
        input.accel[0] = input.accel[1] = input.accel[2] = 0;
    }

    input.left = frame->left;
    input.right = frame->right;
    input.local_left = frame->local_left;
    input.local_right = frame->local_right;

    MappingResult result = {0};
    int status = engine_step(&input, &result, elapsed);
    if (status)
        return status;

    frame->output.buttons = result.buttons;
    frame->output.sticks[0] = result.sticks[0];
    frame->output.sticks[1] = result.sticks[1];
    frame->output.lt = result.lt;
    frame->output.sticks[2] = result.sticks[2];
    frame->output.sticks[3] = result.sticks[3];
    frame->output.rt = result.rt;
    frame->output.left = result.feedback.left;
    frame->output.right = result.feedback.right;
    frame->output.status[0] = result.feedback.local_left;
    frame->output.status[1] = result.feedback.local_right;
    frame->output.valid = 1;
    make_reports(&frame->keyboard, &result);
    return 0;
}
