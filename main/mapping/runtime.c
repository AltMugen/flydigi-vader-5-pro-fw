#include "mapping/runtime.h"
#include "mapping/buttons.h"
#include "mapping/events.h"
#include "mapping/tilt.h"
#include "mapping/zones.h"

MappingRuntime runtime;

/* An analog trigger counts as a key. It has separate press and release
 * thresholds, on the 10-bit scale of MappingInput. */
enum { TRIGGER_PRESS = 560, TRIGGER_RELEASE = 464 };

static _Bool left_down, right_down;

static inline _Bool trigger_down(uint16_t value, _Bool *down)
{
    if (value >= TRIGGER_PRESS)
        *down = 1;
    else if (value <= TRIGGER_RELEASE)
        *down = 0;
    return *down;
}

_Bool button_down(const MappingInput *input, uint8_t key)
{
    if (!input)
        return 0;
    if (key < DIGITAL_KEYS)
        return (input->buttons >> key) & 1;
    if (key == PAD_LT)
        return trigger_down(input->lt, &left_down);
    if (key == PAD_RT)
        return trigger_down(input->rt, &right_down);
    return 0;
}

uint32_t button_mask(const MappingInput *input)
{
    if (!input)
        return 0;
    uint32_t mask = input->buttons & ((1u << DIGITAL_KEYS) - 1);
    if (trigger_down(input->lt, &left_down))
        mask |= 1u << PAD_LT;
    if (trigger_down(input->rt, &right_down))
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
    reset_gyro_mapping();
    clear_events(&rt->events);
    rt->held = 0;
    rt->buttons = 0;
    rt->changed = 0;
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        reset_button(&rt->keys[i]);
        rt->keys[i].down = 0;
        rt->holds[i] = 0;
    }
    memset(rt->key_refs, 0, sizeof rt->key_refs);
    memset(rt->modifier_refs, 0, sizeof rt->modifier_refs);
    rt->mouse_x = 0;
    rt->mouse_y = 0;
    reset_zones(&rt->zones);
}

void clear_result(MappingResult *result)
{
    if (!result)
        return;
    result->has_keyboard = 0;
    result->has_mouse = 0;
    result->has_media = 0;
    result->has_analog = 0;
    result->has_feedback = 0;
    result->force_left = 0;
    result->force_right = 0;
    result->force_lt = 0;
    result->force_rt = 0;
    result->keyboard.count = 0;
    result->keyboard.modifiers = 0;
    memset(result->keyboard.keys, 0, sizeof result->keyboard.keys);
    memset(result->mouse.buttons, 0, sizeof result->mouse.buttons);
    result->mouse.dx = 0;
    result->mouse.dy = 0;
    result->mouse.wheel = 0;
    result->media.code = UINT8_MAX;
    result->analog.move_x = 0;
    result->analog.move_y = 0;
    result->analog.scroll = 0;
    result->analog.left_stick[0] = 0;
    result->analog.left_stick[1] = 0;
    result->analog.right_stick[0] = 0;
    result->analog.right_stick[1] = 0;
    result->analog.left_trigger = 0;
    result->analog.right_trigger = 0;
    result->analog.motion[0] = 0;
    result->analog.motion[1] = 0;
    result->feedback.left = 0;
    result->feedback.right = 0;
    result->feedback.local_left = 0;
    result->feedback.local_right = 0;
}
