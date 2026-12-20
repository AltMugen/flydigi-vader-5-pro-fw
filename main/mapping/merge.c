#include "mapping/merge.h"
#include "mapping/held_actions.h"
#include "base/ram_code.h"
#include "base/axis_math.h"
#include "base/side.h"
#include "base/util.h"
#include <stdbool.h>

enum {
    GAMEPAD_BUTTONS = (1u << GAMEPAD_KEYS) - 1,
    /* Actions whose output is more than a gamepad button. */
    EXTENDED_ACTIONS = BINDS_KEY | BINDS_MOUSE | BINDS_MEDIA | BINDS_POINTER | BINDS_STICK |
        BINDS_TRIGGER | BINDS_MOTION,
    /* A stick action gives a signed byte; the frame carries 16 bits. */
    STICK_ACTION_SCALE = 256
};

static inline bool has_output(const HeldOutputs *held)
{
    if (held->has_keyboard || held->has_mouse || held->has_media || held->has_analog ||
        held->has_feedback || held->force_left || held->force_right || held->force_lt)
        return true;
    return held->force_rt;
}

static inline void apply_overrides(FrameResult *out)
{
    const HeldOutputs *extra = &out->extra;
    if (extra->force_left) {
        out->sticks[AXIS_LX] = (int16_t)(extra->analog.left_stick[0] * STICK_ACTION_SCALE);
        out->sticks[AXIS_LY] = (int16_t)(extra->analog.left_stick[1] * STICK_ACTION_SCALE);
    }
    if (extra->force_right) {
        out->sticks[AXIS_RX] = (int16_t)(extra->analog.right_stick[0] * STICK_ACTION_SCALE);
        out->sticks[AXIS_RY] = (int16_t)(extra->analog.right_stick[1] * STICK_ACTION_SCALE);
    }
    if (extra->force_lt)
        out->lt = extra->analog.left_trigger;
    if (extra->force_rt)
        out->rt = extra->analog.right_trigger;
}

/* The gamepad buttons that running macros hold. */
static inline uint32_t macro_buttons(const MappingRuntime *rt)
{
    uint32_t mask = 0;
    for (unsigned i = 0; i < ARRAY_SIZE(rt->players); ++i) {
        if (rt->players[i].active)
            mask |= rt->players[i].held;
    }
    return mask & GAMEPAD_BUTTONS;
}

static inline void add_mouse(MouseResult *mouse, const MouseResult *other)
{
    int16_t dx = (int16_t)(mouse->dx + other->dx);
    int16_t dy = (int16_t)(mouse->dy + other->dy);
    int16_t wheel = (int16_t)(mouse->wheel + other->wheel);
    mouse->dx = clamp_mouse(dx);
    mouse->dy = clamp_mouse(dy);
    mouse->wheel = clamp_mouse(wheel);
    for (unsigned i = 0; i < ARRAY_SIZE(mouse->buttons); ++i)
        mouse->buttons[i] = mouse->buttons[i] ? true : other->buttons[i];
}

/* A motion action raises the motors to its own level and never lowers them. */
static inline void add_motion(HeldOutputs *extra)
{
    const uint8_t *motion = extra->analog.motion;
    if (motion[0]) {
        if (motion[0] > extra->feedback.left)
            extra->feedback.left = motion[0];
        extra->has_feedback = true;
    }
    if (motion[1]) {
        if (motion[1] > extra->feedback.right)
            extra->feedback.right = motion[1];
        extra->has_feedback = true;
    }
}

RAM_CODE void merge_actions(MappingRuntime *rt, const MappingLayer *layer, FrameResult *out)
{
    if (!rt || !out)
        return;

    const HeldOutputs *held = &rt->outputs;
    HeldOutputs *extra = &out->extra;
    bool extended = (layer->actions & EXTENDED_ACTIONS) && has_output(held);
    uint32_t macros = layer->features & FEATURE_MACROS ? macro_buttons(rt) : 0;

    if (!extended && !rt->held && !macros) {
        out->buttons = (rt->buttons & ~layer->consumed) & GAMEPAD_BUTTONS;
        return;
    }

    /* The curve stage may have already generated mouse and motor output. */
    MouseResult mouse = extra->mouse;
    FeedbackResult feedback = extra->feedback;
    bool have_mouse = extra->has_mouse;
    bool have_feedback = extra->has_feedback;

    if (extended) {
        extra->keyboard = held->keyboard;
        extra->mouse = held->mouse;
        extra->media = held->media;
        extra->analog = held->analog;
        extra->feedback = held->feedback;
    }
    if (have_feedback) {
        extra->feedback = feedback;
        extra->has_feedback = true;
    }
    if (have_mouse) {
        add_mouse(&extra->mouse, &mouse);
        extra->has_mouse = true;
    }

    if (extended) {
        add_motion(extra);
        extra->has_keyboard = held->has_keyboard;
        extra->has_mouse = extra->has_mouse ? true : held->has_mouse;
        extra->has_media = held->has_media;
        extra->has_analog = held->has_analog;
        extra->force_left = held->force_left;
        extra->force_right = held->force_right;
        extra->force_lt = held->force_lt;
        extra->force_rt = held->force_rt;
    }

    if (extended && held->has_analog) {
        extra->analog.move_x = mouse_delta(&rt->mouse_x, held->analog.move_x);
        extra->analog.move_y = mouse_delta(&rt->mouse_y, held->analog.move_y);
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
