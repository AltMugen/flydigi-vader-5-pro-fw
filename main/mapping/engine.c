#include "mapping/engine.h"
#include "mapping/button_states.h"
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/pass.h"
#include "mapping/runtime.h"
#include "mapping/tilt.h"
#include <stdbool.h>

/* What the engine runs with until a mapping is loaded. */
enum { DEFAULT_VERSION = 5, DEFAULT_HOLD_MS = 300, DEFAULT_DOUBLE_MS = 200 };

/* What the engine works on. Only this file names the three; every stage gets
 * the ones it needs as arguments. */
static MappingRuntime runtime;       /* what the keys and their actions carry between samples */
static MappingConfig mapping_config; /* the loaded blob; load_mapping() replaces it */
static MappingLayer layer;           /* the layer in use, expanded from the blob */

static bool ready; /* engine_reset() has run; nothing steps or loads before it */

/* Put the runtime, the configuration and the expanded layer back to what they
 * are before a mapping is loaded. engine_init() does this once; a test calls
 * it to start over. The curves start over with it; the tilt keeps its own
 * state. */
void engine_reset(void)
{
    memset(&runtime, 0, sizeof runtime);
    runtime_init(&runtime);
    memset(&mapping_config, 0, sizeof mapping_config);
    mapping_config.version = DEFAULT_VERSION;
    mapping_config.hold_ms = DEFAULT_HOLD_MS;
    mapping_config.double_ms = DEFAULT_DOUBLE_MS;
    mapping_config.layer_count = 1;
    mapping_config.slot_count = 1;
    clear_layer(&layer);
    ready = true;
    reset_buttons(&runtime, &mapping_config);
    curves_init();
}

void engine_init(void)
{
    if (!ready)
        engine_reset();
}

static bool controls_idle(const MappingInput *input)
{
    if (input->sticks[0] || input->sticks[1] || input->sticks[2] || input->sticks[3] || input->lt ||
        input->rt || input->gyro[0] || input->gyro[1] || input->gyro[2] || input->left ||
        input->right || input->local_left || input->local_right || runtime.events.count)
        return false;

    for (int i = 0; i < KEY_COUNT; ++i) {
        const ButtonState *key = &runtime.keys[i];
        if (key->gesture || key->edge || key->down || key->latched || runtime.holds[i])
            return false;
    }
    for (int i = 0; i < 4; ++i) {
        if (runtime.players[i].active || runtime.players[i].stopping)
            return false;
    }
    if (runtime.turbo[0].phase || runtime.turbo[1].phase)
        return false;

    const HeldOutputs *out = &runtime.outputs;
    return !(out->has_keyboard || out->has_mouse || out->has_media || out->has_analog ||
             out->has_feedback || out->force_left || out->force_right || out->force_lt ||
             out->force_rt);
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
    if (!ready)
        return MAPPING_NOT_READY;
    if (!input || !out)
        return MAPPING_NO_DATA;
    if (!elapsed)
        return MAPPING_NO_TIME;

    clear_outputs(&out->extra);
    runtime.time += elapsed;
    if (can_skip_frame(input)) {
        memset(out, 0, sizeof *out);
        return MAPPING_OK;
    }
    /* One sample, in order: sample the keys, shape the axes with the curves,
     * run the action stages (sources, bindings, events, layer switch, timers,
     * suppression, merge; see process_actions()), then map the tilt. */
    sample_keys(&runtime, input);
    process_curves(&runtime, input, out, elapsed);
    process_actions(&runtime, &mapping_config, &layer, input, out, elapsed);
    tilt_apply(&runtime, input, out, elapsed);
    return MAPPING_OK;
}

MappingStatus engine_load(const uint8_t *data, uint32_t size)
{
    if (!ready)
        return MAPPING_NOT_READY;
    if (!data)
        return MAPPING_NO_DATA;
    if (!size)
        return MAPPING_EMPTY;
    return load_mapping(&runtime, &mapping_config, &layer, data, size) ? MAPPING_OK
                                                                       : MAPPING_REFUSED;
}

static const MappingVersion version = {1, 10, "Oct 30 2026 17:00:56", "standard", 16, 4};

const MappingVersion *engine_version(void)
{
    return &version;
}
