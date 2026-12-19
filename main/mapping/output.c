#include "engine.h"
#include "runtime.h"
#include <stdbool.h>

extern const uint8_t mapping_bits[8];

/* Weights reproduce the branch layout in the factory build. */
#define EXPECT(condition, p) __builtin_expect_with_probability(!!(condition), 1, p)

enum { REPORT_MOUSE = 2, REPORT_KEYBOARD = 4, REPORT_SYSTEM = 8, REPORT_CONSUMER = 16 };

static uint8_t last_modifiers, last_keys[3], last_mouse, last_consumer;
static uint8_t last_media = UINT8_MAX;

static inline int pending_release(void)
{
    if (last_modifiers || last_keys[0] || last_keys[1] || last_keys[2] || last_mouse)
        return 1;
    return last_media != UINT8_MAX;
}

static inline bool previous_keys(void)
{
    return last_modifiers
        || EXPECT(last_keys[0] || last_keys[1] || last_keys[2], 0.945);
}

static inline uint32_t button_bit(uint32_t raw, unsigned from, unsigned to)
{
    return ((raw >> from) & 1u) << to;
}

static inline uint32_t map_buttons(uint32_t raw)
{
    uint32_t mask = 0;

    /* A, B, X, Y, LB, RB, Select, Start, LS, RS */
    mask |= button_bit(raw, 4, 0);
    mask |= button_bit(raw, 5, 1);
    mask |= button_bit(raw, 7, 2);
    mask |= button_bit(raw, 8, 3);
    mask |= button_bit(raw, 10, 4);
    mask |= button_bit(raw, 11, 5);
    mask |= button_bit(raw, 6, 6);
    mask |= button_bit(raw, 9, 7);
    mask |= button_bit(raw, 14, 8);
    mask |= button_bit(raw, 15, 9);

    /* D-pad in up, down, left, right order. */
    mask |= button_bit(raw, 0, 10);
    mask |= button_bit(raw, 2, 11);
    mask |= button_bit(raw, 3, 12);
    mask |= button_bit(raw, 1, 13);

    /* C, Z and the six extra buttons. */
    mask |= button_bit(raw, 16, 14);
    mask |= button_bit(raw, 17, 15);
    mask |= button_bit(raw, 18, 16);
    mask |= button_bit(raw, 19, 17);
    mask |= button_bit(raw, 20, 18);
    mask |= button_bit(raw, 21, 19);
    mask |= button_bit(raw, 22, 20);
    mask |= button_bit(raw, 23, 21);
    return mask;
}

static inline int8_t clip_wheel(int wheel)
{
    if (wheel > INT8_MAX)
        return INT8_MAX;
    if (wheel < INT8_MIN)
        return INT8_MIN;
    return wheel;
}

static inline uint8_t mouse_buttons(const uint8_t *buttons)
{
    uint8_t mask = 0;
    for (unsigned i = 0; i < 5; ++i) {
        if (buttons[i])
            mask |= 1u << i;
    }

    /* Some actions put a single packed mask in the first byte. */
    if (EXPECT(mask == 1, 0.3) && buttons[0] > 1
        && !buttons[1] && !buttons[2] && !buttons[3] && !buttons[4])
        mask = buttons[0] & 31;
    return mask;
}

static inline uint16_t consumer_code(uint8_t code)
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
    bool consumer = false;
    bool active = false;
    uint8_t code = result->media.code;

    if (EXPECT(result->has_media, 0.4) && code != UINT8_MAX) {
        if (EXPECT(code < 8, 0.25)) {
            uint8_t key = mapping_bits[code];
            if (key) {
                out->system_key = key;
                current = code;
                active = true;
                flags |= REPORT_SYSTEM;
            }
        } else {
            uint16_t key = consumer_code(code);
            if (key) {
                out->consumer_key = key;
                current = code;
                active = true;
                consumer = true;
                flags |= REPORT_CONSUMER;
            }
        }
    }

    /* A release goes to the same report as the preceding press. */
    if (!active && EXPECT(last_media != UINT8_MAX, 0.7)) {
        if (last_consumer)
            flags |= REPORT_CONSUMER;
        else
            flags |= REPORT_SYSTEM;
    }
    last_media = current;
    last_consumer = consumer;
    return flags;
}

static inline void make_reports(KeyboardMouse *out, const MappingResult *result)
{
    uint8_t flags = 0;
    bool has_keyboard = result->has_keyboard;
    bool has_mouse = result->has_mouse;
    bool has_media = result->has_media;
    bool has_analog = result->has_analog;

    if (EXPECT(has_keyboard, 0.53) || EXPECT(has_mouse, 0.21)
        || EXPECT(has_media, 0.21) || EXPECT(has_analog, 0.3) || pending_release()) {
        out->flags = 0;
        out->modifiers = 0;
        out->keys[0] = 0;
        out->keys[1] = 0;
        out->keys[2] = 0;
        out->mouse_buttons = 0;
        out->dx = 0;
        out->dy = 0;
        out->wheel = 0;
        out->system_key = 0;
        out->consumer_key = 0;

        uint8_t modifiers = 0;
        uint8_t keys[3] = {0, 0, 0};
        if (has_keyboard) {
            modifiers = result->keyboard.modifiers;
            for (uint8_t i = 0; i < 3 && i < result->keyboard.count; ++i)
                keys[i] = result->keyboard.keys[i];
        }
        if (previous_keys() || EXPECT(has_keyboard, 0.01)) {
            flags |= REPORT_KEYBOARD;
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
            dx = result->mouse.dx;
            dy = result->mouse.dy;
            wheel = result->mouse.wheel;
        }
        if (EXPECT(has_analog, 0.5)
            && (result->analog.move_x || result->analog.move_y || result->analog.scroll)) {
            dx += result->analog.move_x;
            dy += result->analog.move_y;
            wheel += result->analog.scroll;
        }
        if (buttons || last_mouse || dx || dy || wheel) {
            flags |= REPORT_MOUSE;
            out->dx = dx;
            out->dy = dy;
            out->wheel = clip_wheel(wheel);
        }
        last_mouse = buttons;
        flags |= media_report(out, result);
    }
    out->flags = flags;
}

int engine_process(MappingFrame *frame, uint16_t elapsed)
{
    if (EXPECT(!frame, 0.12))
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
