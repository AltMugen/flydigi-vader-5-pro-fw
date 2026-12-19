#include "motor.h"
#include "stream.h"
#include "waveform.h"
#include "driver/motors.h"
#include "driver/pins.h"
#include <stdbool.h>
#include <stddef.h>

uint8_t left_level, right_level;
uint32_t left_phase, right_phase;
uint8_t grip_modes[2];

static uint8_t grip_level(uint8_t side, uint8_t level)
{
    const LevelPoint *curve = side == 0 ? weak_levels : strong_levels;
    if (!level)
        return curve[0].output;
    for (unsigned i = 1; i < 13; ++i) {
        if (level <= curve[i].input) {
            const LevelPoint *a = &curve[i - 1], *b = &curve[i];
            uint16_t span = b->input - a->input;
            uint16_t rise = b->output - a->output;
            uint16_t offset = level - a->input;
            return a->output + (offset * rise + span / 2) / span;
        }
    }
    return curve[12].output;
}

void set_grip_mode(uint8_t side, uint8_t mode)
{
    if (side < 2)
        grip_modes[side] = mode;
}

void grip_motor_init(void)
{
    left_level = 0;
    right_level = 0;
    left_phase = 0;
    right_phase = 0;
}

void set_grip_levels(uint8_t left, uint8_t right)
{
    if (!left)
        left_phase = 0;
    if (!right)
        right_phase = 0;
    left_level = left;
    right_level = right;
    if (pin_status() != 1)
        drive_grips(left, right);
}

static uint8_t direct_level(uint8_t side, uint8_t value, bool active,
                            bool override, uint8_t level)
{
    return !override && active ? grip_level(side, value) : level;
}

static uint8_t rumble_enabled(uint8_t side)
{
    if (grip_modes[side] == 1)
        return 1;
    return 0;
}

static bool pwm_enabled(void)
{
    if (pin_status() == 1)
        return true;
    return false;
}

static uint8_t level_sample(uint8_t level, uint32_t *phase)
{
    if (!level) {
        *phase = 0;
        return 128;
    }
    float gain = ((uint32_t)level / 255.0f) * 0.18f;
    if (gain < 0.04f)
        gain = 0.04f;
    return (render_wave(0, 80.0f, gain, 2000, phase) + 32768) >> 8;
}

static void drive_feedback(uint8_t left, uint8_t right, uint8_t use_l, uint8_t use_r,
                           uint8_t left_override, uint8_t right_override)
{
    uint8_t l = direct_level(0, left, use_l, left_override, left_level);
    uint8_t r = direct_level(1, right, use_r, right_override, right_level);

    if (left_override || right_override || use_l || use_r)
        drive_grips(l, r);
    else
        drive_grips(0, 0);
}

void update_grips(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt,
                  uint8_t feedback, uint8_t locked, uint8_t *left_out, uint8_t *right_out)
{
    bool rumble_l = rumble_enabled(0);
    bool rumble_r = rumble_enabled(1);
    bool pwm = pwm_enabled();
    uint8_t left_override = 0, right_override = 0;

    if (left_level)
        left_override = 1;
    if (right_level)
        right_override = 1;

    if (!pwm) {
        uint8_t use_l = feedback && !locked && rumble_l;
        uint8_t use_r = feedback && !locked && rumble_r;
        drive_feedback(left, right, use_l, use_r, left_override, right_override);

        /* Report the requested levels even when feedback is locked. */
        left_out[0] = left_out[1] = left_override ? left_level : rumble_l ? left : 128;
        right_out[0] = right_out[1] = right_override ? right_level : rumble_r ? right : 128;
        return;
    }

    if (motor_stream_active() && !rumble_l && !rumble_r && !left_override && !right_override) {
        left_out[0] = left_out[1] = 128;
        right_out[0] = right_out[1] = 128;
        return;
    }

    uint8_t l[2], r[2];
    uint8_t trigger_l[2], trigger_r[2], grip_l[2], grip_r[2];
    if (rumble_l || rumble_r)
        render_rumble(2, left, right, lt, rt, trigger_l, trigger_r, grip_l, grip_r);

    for (unsigned i = 0; i < 2; ++i) {
        l[i] = rumble_l ? grip_l[i] : 128;
        r[i] = rumble_r ? grip_r[i] : 128;
        if (left_override)
            l[i] = level_sample(left_level, &left_phase);
        if (right_override)
            r[i] = level_sample(right_level, &right_phase);
    }

    bool play_left = left_override || (rumble_l && left);
    bool play_right = right_override || (rumble_r && right);
    bool play = play_left || play_right;
    if (play) {
        for (unsigned i = 0; i < 2; ++i)
            grip_sample(play_left ? l[i] : 128, play_right ? r[i] : 128);
    } else {
        clear_grips();
    }

    left_out[0] = l[0];
    left_out[1] = l[1];
    right_out[0] = r[0];
    right_out[1] = r[1];
}

void write_grip_samples(const uint8_t *left, const uint8_t *right, uint32_t count)
{
    uint8_t lt = grip_modes[0], rt = grip_modes[1];
    bool enabled = lt == 2 || rt == 2;
    if (pin_status() != 1)
        return;
    if (!enabled)
        return;
    if (lt != 2)
        left = NULL;
    if (rt != 2)
        right = NULL;
    if ((!left && !right) || !count) {
        stop_grips();
        clear_grips();
        return;
    }
    for (uint32_t i = 0; i < count; ++i)
        grip_sample(left ? left[i] : 128, right ? right[i] : 128);
}

void silence_grips(void)
{
    right_level = 0;
    left_level = 0;
    right_phase = 0;
    left_phase = 0;
    if (pin_status() == 1) {
        stop_grips();
        clear_grips();
    } else {
        drive_grips(0, 0);
    }
}
