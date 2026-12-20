#include "mapping/runtime.h"
#include "mapping/button_states.h"
#include "mapping/event_queue.h"
#include "mapping/tilt.h"
#include "mapping/zones.h"

MappingRuntime runtime;

/* An analog trigger counts as a key. It has separate press and release
 * thresholds, on the 10-bit scale of MappingInput. */
enum { TRIGGER_PRESS = 560, TRIGGER_RELEASE = 464 };

static inline bool trigger_down(uint16_t value, bool *down)
{
    if (value >= TRIGGER_PRESS)
        *down = true;
    else if (value <= TRIGGER_RELEASE)
        *down = false;
    return *down;
}

bool button_down(MappingRuntime *rt, const MappingInput *input, uint8_t key)
{
    if (!input)
        return false;
    if (key < DIGITAL_KEYS)
        return (input->buttons >> key) & 1;
    if (key == PAD_LT)
        return trigger_down(input->lt, &rt->trigger_down[LEFT]);
    if (key == PAD_RT)
        return trigger_down(input->rt, &rt->trigger_down[RIGHT]);
    return false;
}

uint32_t button_mask(MappingRuntime *rt, const MappingInput *input)
{
    if (!input)
        return 0;
    uint32_t mask = input->buttons & ((1u << DIGITAL_KEYS) - 1);
    if (trigger_down(input->lt, &rt->trigger_down[LEFT]))
        mask |= 1u << PAD_LT;
    if (trigger_down(input->rt, &rt->trigger_down[RIGHT]))
        mask |= 1u << PAD_RT;
    return mask;
}

void runtime_clear(MappingRuntime *rt)
{
    if (!rt)
        return;
    memset(rt, 0, sizeof *rt);
    events_init(&rt->events);
    init_zones(&rt->zones);
    runtime_reset(rt);
}

void runtime_init(MappingRuntime *rt)
{
    if (rt)
        runtime_clear(rt);
}

void runtime_reset(MappingRuntime *rt)
{
    tilt_reset();
    clear_events(&rt->events);
    rt->held = 0;
    rt->buttons = 0;
    rt->changed = 0;
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        reset_button(&rt->keys[i]);
        rt->keys[i].down = false;
        rt->holds[i] = 0;
    }
    memset(rt->key_refs, 0, sizeof rt->key_refs);
    memset(rt->modifier_refs, 0, sizeof rt->modifier_refs);
    rt->mouse_x = 0;
    rt->mouse_y = 0;
    reset_zones(&rt->zones);
}

void clear_outputs(HeldOutputs *outputs)
{
    if (!outputs)
        return;
    outputs->has_keyboard = false;
    outputs->has_mouse = false;
    outputs->has_media = false;
    outputs->has_analog = false;
    outputs->has_feedback = false;
    outputs->force_left = false;
    outputs->force_right = false;
    outputs->force_lt = false;
    outputs->force_rt = false;
    outputs->keyboard.count = 0;
    outputs->keyboard.modifiers = 0;
    memset(outputs->keyboard.keys, 0, sizeof outputs->keyboard.keys);
    memset(outputs->mouse.buttons, 0, sizeof outputs->mouse.buttons);
    outputs->mouse.dx = 0;
    outputs->mouse.dy = 0;
    outputs->mouse.wheel = 0;
    outputs->media.code = UINT8_MAX;
    outputs->analog.move_x = 0;
    outputs->analog.move_y = 0;
    outputs->analog.scroll = 0;
    outputs->analog.left_stick[0] = 0;
    outputs->analog.left_stick[1] = 0;
    outputs->analog.right_stick[0] = 0;
    outputs->analog.right_stick[1] = 0;
    outputs->analog.left_trigger = 0;
    outputs->analog.right_trigger = 0;
    outputs->analog.motion[0] = 0;
    outputs->analog.motion[1] = 0;
    outputs->feedback.left = 0;
    outputs->feedback.right = 0;
    outputs->feedback.local_left = 0;
    outputs->feedback.local_right = 0;
}
