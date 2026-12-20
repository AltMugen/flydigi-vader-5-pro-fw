#include "engine.h"
#include "runtime.h"
#include <stdbool.h>

MappingRuntime runtime;
static uint8_t ready;

int engine_init(void)
{
    if (ready)
        return 0;
    memset(&runtime, 0, sizeof runtime);
    runtime_init(&runtime);
    memset(&mapping_config, 0, sizeof mapping_config);
    mapping_config.version = 5;
    mapping_config.hold_ms = 300;
    mapping_config.double_ms = 200;
    mapping_config.layer_count = 1;
    mapping_config.slot_count = 1;
    clear_layer();
    ready = 1;
    reset_buttons(&mapping_config, &runtime);
    curves_init();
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

    const MappingResult *out = &runtime.result;
    return !(out->has_keyboard || out->has_mouse || out->has_media || out->has_analog ||
             out->has_feedback || out->force_left || out->force_right || out->force_lt ||
             out->force_rt);
}

/* An apparently neutral frame may still advance a macro or release a key. */
static bool can_skip_frame(const MappingInput *input)
{
    if (gyro_mapped())
        return false;
    if (!input->buttons)
        return controls_idle(input);
    return false;
}

int engine_step(const MappingInput *input, MappingResult *out, uint16_t elapsed)
{
    if (!ready)
        return 1;
    if (!input || !out)
        return 2;
    if (!elapsed)
        return 3;

    clear_result(out);
    runtime.time += elapsed;
    if (can_skip_frame(input)) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    sample_keys(input);
    apply_curves(input, out, elapsed);
    process_actions(input, out, elapsed);
    map_gyro(input, out, elapsed);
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

const MappingVersion mapping_version = {1, 10, "Oct 30 2026 17:00:56", "standard", 16, 4};

const MappingVersion *engine_version(void)
{
    return &mapping_version;
}
