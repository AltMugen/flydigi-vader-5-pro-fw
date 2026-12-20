#include "mapping/engine.h"
#include "mapping/buttons.h"
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/pass.h"
#include "mapping/runtime.h"
#include "mapping/tilt.h"
#include <stdbool.h>

/* What the engine runs with until a mapping is loaded. */
enum { DEFAULT_VERSION = 5, DEFAULT_HOLD_MS = 300, DEFAULT_DOUBLE_MS = 200 };

static bool ready; /* engine_reset() has run; nothing steps or loads before it */

/* Put the runtime, the configuration and the expanded layer back to what they
 * are before a mapping is loaded. engine_init() does this once; a test calls
 * it to start over. The curves and the tilt keep their own state. */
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
    clear_layer();
    ready = true;
    reset_buttons(&runtime, &mapping_config);
    curves_init();
}

int engine_init(void)
{
    if (!ready)
        engine_reset();
    return 0;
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

int engine_step(const MappingInput *input, FrameResult *out, uint16_t elapsed)
{
    if (!ready)
        return 1;
    if (!input || !out)
        return 2;
    if (!elapsed)
        return 3;

    clear_outputs(&out->extra);
    runtime.time += elapsed;
    if (can_skip_frame(input)) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    /* One sample, in order: sample the keys, shape the axes with the curves,
     * run the action stages (sources, bindings, events, layer switch, timers,
     * suppression, merge; see process_actions()), then map the tilt. */
    sample_keys(input);
    apply_curves(input, out, elapsed);
    process_actions(input, out, elapsed);
    tilt_apply(input, out, elapsed);
    return 0;
}

int engine_load(const uint8_t *data, uint32_t size)
{
    if (!ready)
        return 1;
    if (!data)
        return 2;
    if (!size)
        return 6;
    return load_mapping(&mapping_config, data, size) ? 0 : 5;
}

static const MappingVersion version = {1, 10, "Oct 30 2026 17:00:56", "standard", 16, 4};

const MappingVersion *engine_version(void)
{
    return &version;
}
