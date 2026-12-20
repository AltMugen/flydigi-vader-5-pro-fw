#include "mapping/merge.h"
#include "mapping/actions.h"
#include "base/ram_code.h"
#include "base/axis_math.h"
#include <stdbool.h>

enum {
    GAMEPAD_BUTTONS = (1u << GAMEPAD_KEYS) - 1,
    /* Actions whose output is more than a gamepad button. */
    EXTENDED_ACTIONS = BINDS_KEY | BINDS_MOUSE | BINDS_MEDIA | BINDS_POINTER | BINDS_STICK |
        BINDS_TRIGGER | BINDS_MOTION,
    /* A stick action gives a signed byte; the frame carries 16 bits. */
    STICK_ACTION_SCALE = 256
};

static inline bool has_output(const MappingResult *result)
{
    if (result->has_keyboard || result->has_mouse || result->has_media || result->has_analog ||
        result->has_feedback || result->force_left || result->force_right || result->force_lt)
        return true;
    return result->force_rt;
}

static inline void apply_overrides(MappingResult *out)
{
    if (out->force_left) {
        out->sticks[0] = (int16_t)(out->analog.left_stick[0] * STICK_ACTION_SCALE);
        out->sticks[1] = (int16_t)(out->analog.left_stick[1] * STICK_ACTION_SCALE);
    }
    if (out->force_right) {
        out->sticks[2] = (int16_t)(out->analog.right_stick[0] * STICK_ACTION_SCALE);
        out->sticks[3] = (int16_t)(out->analog.right_stick[1] * STICK_ACTION_SCALE);
    }
    if (out->force_lt)
        out->lt = out->analog.left_trigger;
    if (out->force_rt)
        out->rt = out->analog.right_trigger;
}

RAM_CODE void merge_actions(MappingRuntime *rt, const MappingLayer *layer, MappingResult *out)
{
    if (!rt || !out)
        return;

    bool extended = (layer->actions & EXTENDED_ACTIONS) && has_output(&rt->result);
    uint32_t macros = 0;
    if (layer->features & FEATURE_MACROS) {
        uint32_t mask = 0;
        for (int i = 0; i < 4; ++i) {
            if (rt->players[i].active)
                mask |= rt->players[i].held;
        }
        macros = mask & GAMEPAD_BUTTONS;
    }

    if (!extended && !rt->held && !macros) {
        out->buttons = (rt->buttons & ~layer->consumed) & GAMEPAD_BUTTONS;
        return;
    }

    /* The curve stage may have already generated mouse and motor output. */
    MouseResult mouse = out->mouse;
    FeedbackResult feedback = out->feedback;
    bool have_mouse = out->has_mouse;
    bool have_feedback = out->has_feedback;

    if (extended) {
        out->keyboard = rt->result.keyboard;
        out->mouse = rt->result.mouse;
        out->media = rt->result.media;
        out->analog = rt->result.analog;
        out->feedback = rt->result.feedback;
    }
    if (have_feedback) {
        out->feedback = feedback;
        out->has_feedback = true;
    }
    if (have_mouse) {
        int16_t dx = (int16_t)(out->mouse.dx + mouse.dx);
        int16_t dy = (int16_t)(out->mouse.dy + mouse.dy);
        int16_t wheel = (int16_t)(out->mouse.wheel + mouse.wheel);
        out->mouse.dx = clamp_mouse(dx);
        out->mouse.dy = clamp_mouse(dy);
        out->mouse.wheel = clamp_mouse(wheel);
        for (int i = 0; i < 8; ++i)
            out->mouse.buttons[i] = out->mouse.buttons[i] ? true : mouse.buttons[i];
        out->has_mouse = true;
    }

    if (extended) {
        if (out->analog.motion[0]) {
            if (out->analog.motion[0] > out->feedback.left)
                out->feedback.left = out->analog.motion[0];
            out->has_feedback = true;
        }
        if (out->analog.motion[1]) {
            if (out->analog.motion[1] > out->feedback.right)
                out->feedback.right = out->analog.motion[1];
            out->has_feedback = true;
        }

        out->has_keyboard = rt->result.has_keyboard;
        out->has_mouse = out->has_mouse ? true : rt->result.has_mouse;
        out->has_media = rt->result.has_media;
        out->has_analog = rt->result.has_analog;
        out->force_left = rt->result.force_left;
        out->force_right = rt->result.force_right;
        out->force_lt = rt->result.force_lt;
        out->force_rt = rt->result.force_rt;
    }

    if (extended && rt->result.has_analog) {
        out->analog.move_x = mouse_delta(&rt->mouse_x, rt->result.analog.move_x);
        out->analog.move_y = mouse_delta(&rt->mouse_y, rt->result.analog.move_y);
    } else {
        rt->mouse_x = 0;
        rt->mouse_y = 0;
    }

    uint32_t buttons = ((rt->buttons & ~layer->consumed) | rt->held) & GAMEPAD_BUTTONS;
    buttons |= macros;
    out->buttons = buttons;
    if (extended)
        apply_overrides(out);
}
