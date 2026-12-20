#include "mapping/engine.h"
#include "mapping/button_states.h"
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/pass.h"
#include "mapping/runtime.h"
#include "mapping/tilt.h"
#include "base/side.h"
#include "base/util.h"
#include <stdbool.h>

/* What the engine runs with until a mapping is loaded. */
enum { DEFAULT_VERSION = 5, DEFAULT_HOLD_MS = 300, DEFAULT_DOUBLE_MS = 200 };

/* What the engine works on. Only this file names it; every stage gets the
 * parts it needs as arguments. */
static struct {
    MappingRuntime runtime; /* what the keys and their actions carry between samples */
    MappingConfig config;   /* the loaded blob; load_mapping() replaces it */
    MappingLayer layer;     /* the layer in use, expanded from the blob */
    bool ready;             /* engine_reset() has run; nothing steps or loads before it */
} mapping_engine;

/* Put the runtime, the configuration and the expanded layer back to what they
 * are before a mapping is loaded. engine_init() does this once; a test calls
 * it to start over. The curves start over with it; the tilt keeps its own
 * state. */
void engine_reset(void)
{
    memset(&mapping_engine.runtime, 0, sizeof mapping_engine.runtime);
    runtime_init(&mapping_engine.runtime);
    memset(&mapping_engine.config, 0, sizeof mapping_engine.config);
    mapping_engine.config.version = DEFAULT_VERSION;
    mapping_engine.config.hold_ms = DEFAULT_HOLD_MS;
    mapping_engine.config.double_ms = DEFAULT_DOUBLE_MS;
    mapping_engine.config.layer_count = 1;
    mapping_engine.config.slot_count = 1;
    clear_layer(&mapping_engine.layer);
    mapping_engine.ready = true;
    reset_buttons(&mapping_engine.runtime, &mapping_engine.config);
    curves_init();
}

void engine_init(void)
{
    if (!mapping_engine.ready)
        engine_reset();
}

/* The sample moves nothing: the sticks, the triggers, the gyro and the motor
 * levels are at rest. The accelerometer is not looked at, since it reads
 * gravity even when the controller lies still; tilt_mapped() covers the case
 * where it drives something. */
static bool sample_at_rest(const MappingInput *input)
{
    for (unsigned axis = 0; axis < STICK_AXES; ++axis) {
        if (input->sticks[axis])
            return false;
    }
    for (unsigned axis = 0; axis < ARRAY_SIZE(input->gyro); ++axis) {
        if (input->gyro[axis])
            return false;
    }
    return !(input->lt || input->rt || input->left || input->right || input->local_left ||
             input->local_right);
}

/* No key is down, in a gesture, latched or held by a binding. */
static bool keys_idle(const MappingRuntime *rt)
{
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        const ButtonState *key = &rt->keys[i];
        if (key->gesture || key->edge || key->down || key->latched || rt->holds[i])
            return false;
    }
    return true;
}

/* Nothing is timed: no action waits in the queue, no macro plays or is
 * stopping, and no turbo runs. */
static bool timers_idle(const MappingRuntime *rt)
{
    if (rt->events.count)
        return false;
    for (unsigned i = 0; i < ARRAY_SIZE(rt->players); ++i) {
        if (rt->players[i].active || rt->players[i].stopping)
            return false;
    }
    for (unsigned i = 0; i < ARRAY_SIZE(rt->turbo); ++i) {
        if (rt->turbo[i].phase)
            return false;
    }
    return true;
}

/* The bindings hold no output. */
static bool outputs_idle(const HeldOutputs *out)
{
    return !(out->has_keyboard || out->has_mouse || out->has_media || out->has_analog ||
             out->has_feedback || out->force_left || out->force_right || out->force_lt ||
             out->force_rt);
}

static bool controls_idle(const MappingInput *input)
{
    const MappingRuntime *rt = &mapping_engine.runtime;
    return sample_at_rest(input) && keys_idle(rt) && timers_idle(rt) && outputs_idle(&rt->outputs);
}

/* An apparently neutral frame may still advance a macro or release a key. */
static bool can_skip_frame(const MappingInput *input)
{
    if (tilt_mapped())
        return false;
    if (!input->buttons)
        return controls_idle(input);
    return false;
}

MappingStatus engine_step(const MappingInput *input, FrameResult *out, uint16_t elapsed)
{
    if (!mapping_engine.ready)
        return MAPPING_NOT_READY;
    if (!input || !out)
        return MAPPING_NO_DATA;
    if (!elapsed)
        return MAPPING_NO_TIME;

    clear_outputs(&out->extra);
    mapping_engine.runtime.time += elapsed;
    if (can_skip_frame(input)) {
        memset(out, 0, sizeof *out);
        return MAPPING_OK;
    }
    /* One sample, in order: sample the keys, shape the axes with the curves,
     * run the action stages (sources, bindings, events, layer switch, timers,
     * suppression, merge; see process_actions()), then map the tilt. */
    sample_keys(&mapping_engine.runtime, input);
    process_curves(&mapping_engine.runtime, input, out, elapsed);
    process_actions(&mapping_engine.runtime, &mapping_engine.config, &mapping_engine.layer, input,
                    out, elapsed);
    tilt_apply(&mapping_engine.runtime, input, out, elapsed);
    return MAPPING_OK;
}

MappingStatus engine_load(const uint8_t *data, uint32_t size)
{
    if (!mapping_engine.ready)
        return MAPPING_NOT_READY;
    if (!data)
        return MAPPING_NO_DATA;
    if (!size)
        return MAPPING_EMPTY;
    return load_mapping(&mapping_engine.runtime, &mapping_engine.config, &mapping_engine.layer,
                        data, size)
               ? MAPPING_OK
               : MAPPING_REFUSED;
}

static const MappingVersion version = {1, 10, "Oct 30 2026 17:00:56", "standard", 16, 4};

const MappingVersion *engine_version(void)
{
    return &version;
}
