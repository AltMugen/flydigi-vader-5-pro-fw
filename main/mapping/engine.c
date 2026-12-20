#include "mapping/engine.h"
#include "mapping/buttons.h"
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/hid_report.h"
#include "mapping/pass.h"
#include "mapping/runtime.h"
#include "mapping/tilt.h"
#include "base/buttons.h"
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

    FrameResult result = {0};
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
    frame->output.left = result.extra.feedback.left;
    frame->output.right = result.extra.feedback.right;
    frame->output.status[0] = result.extra.feedback.local_left;
    frame->output.status[1] = result.extra.feedback.local_right;
    frame->output.valid = 1;
    make_reports(&frame->keyboard, &result.extra);
    return 0;
}

static const MappingVersion version = {1, 10, "Oct 30 2026 17:00:56", "standard", 16, 4};

const MappingVersion *engine_version(void)
{
    return &version;
}
