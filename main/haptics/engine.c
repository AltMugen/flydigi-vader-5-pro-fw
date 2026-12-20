#include "engine.h"
#include "channels.h"
#include "stats.h"
#include "stream.h"
#include "waveform.h"
#include "driver/delay.h"
#include "driver/motors.h"
#include "protocol/log.h"
#include "system/device.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

HapticEngine engine;
HapticProfile overrides;
uint8_t custom_trigger[2], custom_grip[2];
uint8_t grip_stream;
static uint32_t report_ms;

static void load_profile(const HapticProfile *profile)
{
    load_trigger(0, profile);
    load_trigger(1, profile);
    load_grip(0, profile);
    load_grip(1, profile);
}

void haptics_init(void)
{
    device_info();
    grip_stream = 0;
    bands_init();
    tone_init(&tone_config);
    tone_status();
    effects_init();
    rumble_init();
    ranges_init();
    memset(&overrides, 0, sizeof overrides);
    overrides.version = 2;
    memset(custom_trigger, 0, sizeof custom_trigger);
    memset(custom_grip, 0, sizeof custom_grip);
    for (uint8_t i = 0; i < 2; ++i) {
        engine.trigger[i].mode = TRIGGER_WAVE;
        engine.trigger[i].start = 0;
        engine.trigger[i].gain = 64;
        engine.trigger[i].threshold = 1;
        engine.grip[i].mode = GRIP_WAVE;
        engine.grip[i].gain = 64;
        configure_trigger_wave(i, 2, 64, 1);
        configure_grip_wave(i, 1, 64);
    }
    load_profile(haptic_profile());
}

static bool select_sides(uint8_t which, uint8_t *sides, uint8_t *count)
{
    if (which == HAPTIC_LEFT) {
        sides[0] = HAPTIC_LEFT;
        *count = 1;
    } else if (which == HAPTIC_RIGHT) {
        sides[0] = HAPTIC_RIGHT;
        *count = 1;
    } else if (which == HAPTIC_BOTH) {
        sides[0] = HAPTIC_LEFT;
        sides[1] = HAPTIC_RIGHT;
        *count = 2;
    } else {
        return false;
    }
    return true;
}

int override_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters, uint8_t size)
{
    const HapticProfile *profile = haptic_profile();
    uint8_t group = channel & 0xf0;
    uint8_t which = channel & 0x0f;
    uint8_t sides[2], count;

    if (group == HAPTIC_GRIP && select_sides(which, sides, &count)) {
        if (!mode) {
            for (uint8_t i = 0; i < count; ++i) {
                uint8_t side = sides[i];
                custom_grip[side] = 0;
                overrides.grips[side].mode = GRIP_OFF;
                overrides.grips[side].level = 0;
                load_grip(side, profile);
            }
            return 0;
        }
        if (mode != GRIP_STREAM)
            return -2;
        if (!parameters || size < 2)
            return -3;

        int result = set_effect(channel, mode, parameters, size);
        if (result)
            return result;

        for (uint8_t i = 0; i < count; ++i) {
            uint8_t side = sides[i];
            custom_grip[side] = 1;
            overrides.grips[side].mode = mode;
            overrides.grips[side].level = parameters[0];
        }
        return 0;
    }

    if (channel >= HAPTIC_GRIP || !select_sides(which, sides, &count))
        return -1;

    if (!mode) {
        for (uint8_t i = 0; i < count; ++i) {
            uint8_t side = sides[i];
            custom_trigger[side] = 0;
            TriggerEffect *effect = &overrides.triggers[side];
            effect->mode = TRIGGER_OFF;
            memset(effect->parameters, 0, sizeof effect->parameters);
            load_trigger(side, profile);
        }
        return 0;
    }
    if (mode != TRIGGER_STREAM && mode != TRIGGER_EFFECT)
        return -2;
    if (mode == TRIGGER_STREAM && (!parameters || size < 2))
        return -3;
    if (mode == TRIGGER_EFFECT && (!parameters || size < 4))
        return -3;

    int result = set_effect(channel, mode, parameters, size);
    if (result)
        return result;

    for (uint8_t i = 0; i < count; ++i) {
        uint8_t side = sides[i];
        custom_trigger[side] = 1;
        TriggerEffect *effect = &overrides.triggers[side];
        effect->mode = mode;
        memset(effect->parameters, 0, sizeof effect->parameters);
        size_t length = size < sizeof effect->parameters ? size : sizeof effect->parameters;
        memcpy(effect->parameters, parameters, length);
    }
    return 0;
}

const HapticProfile *haptic_overrides(void)
{
    overrides.version = 2;
    return &overrides;
}

uint32_t trigger_mode(uint8_t side)
{
    if (side > 1)
        return 0;
    return engine.trigger[side].mode;
}

uint32_t grip_mode(uint8_t side)
{
    if (side > 1)
        return 0;
    return engine.grip[side].mode;
}

uint32_t trigger_threshold(uint8_t side)
{
    if (side > 1)
        return 1;
    return engine.trigger[side].threshold;
}

void test_grips(uint8_t left, uint8_t right)
{
    if (!grip_stream)
        drive_grips(left, right);
}

uint8_t has_grip_stream(void)
{
    return grip_stream;
}

void reset_stream_inputs(void)
{
    set_stream_thresholds(0, 0);
    set_stream_inputs(0, 0);
}

void test_stream_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right)
{
    set_stream_gains(lt, rt, left, right);
}

void stop_test_motors(void)
{
    stop_motors();
}

void cancel_pulse(void)
{
    engine.left = 0;
    engine.right = 0;
    engine.remaining = 0;
    engine.long_delay = 0;
    engine.short_delay = 0;
    engine.playing = false;
    engine.locked = 0;
    engine.lock_ms = 0;
    engine.silence_ms = 0;
    silence_grips();
}

void start_pulse(uint16_t on, uint16_t off, uint8_t left, uint8_t right, uint8_t repeat)
{
    engine.on = on;
    engine.off = off;
    engine.pulse_left = left;
    engine.pulse_right = right;
    engine.repeat = repeat;
    engine.count = 0;
    engine.playing = true;
    engine.high = true;
    engine.phase_ms = on;
    engine.left = left;
    engine.right = right;
    engine.remaining = on;
    set_grip_levels(left, right);
}

void start_long_pulse(void)
{
    engine.locked = 1;
    engine.playing = false;
    engine.left = 190;
    engine.right = 200;
    engine.remaining = 400;
    engine.long_delay = 50;
    engine.short_delay = 0;
    set_grip_levels(190, 200);
}

void start_short_pulse(void)
{
    engine.remaining = 200;
    engine.playing = false;
    engine.locked = 1;
    engine.short_delay = 50;
    engine.left = 165;
    engine.right = 171;
    engine.long_delay = 0;
    set_grip_levels(165, 171);
}

static bool maps_trigger(uint8_t mode)
{
    return mode == TRIGGER_PROGRAM || mode == TRIGGER_EFFECT;
}

static uint8_t active_trigger(int mode)
{
    uint8_t result = TRIGGER_OFF;
    if (maps_trigger(mode) || mode == TRIGGER_WAVE)
        result = mode;
    else if (mode == TRIGGER_STREAM && motor_stream_active())
        result = mode;
    return result;
}

static uint8_t active_grip(uint8_t mode)
{
    if (mode == GRIP_WAVE)
        return GRIP_WAVE;
    if (mode == GRIP_STREAM)
        return GRIP_STREAM;
    return GRIP_OFF;
}

static void pulse(uint8_t left, uint8_t right, uint16_t duration)
{
    engine.left = left;
    engine.right = right;
    engine.remaining = duration;
    set_grip_levels(left, right);
}

static void advance_pulse(void)
{
    if (!engine.playing)
        return;
    if (engine.phase_ms)
        --engine.phase_ms;
    if (engine.phase_ms)
        return;

    if (engine.high) {
        engine.high = false;
        engine.left = 0;
        engine.right = 0;
        engine.remaining = 1;
        engine.phase_ms = engine.off;
        set_grip_levels(0, 0);
    } else {
        ++engine.count;
        if (!engine.repeat || engine.count < engine.repeat) {
            engine.high = true;
            engine.phase_ms = engine.on;
            pulse(engine.pulse_left, engine.pulse_right, engine.on);
        } else {
            engine.playing = false;
        }
    }
}

static void pulse_tick(void)
{
    advance_pulse();
    if (engine.long_delay && !--engine.long_delay)
        pulse(75, 85, 350);
    if (engine.short_delay && !--engine.short_delay)
        pulse(65, 71, 150);
    if (engine.remaining && !--engine.remaining) {
        engine.left = 0;
        engine.right = 0;
        engine.locked = 0;
        engine.lock_ms = 0;
        set_grip_levels(0, 0);
    }
}

static const char log_grip[] = "RT g p%u c%u u%u";
static const char log_trigger[] = "RT t p%u c%u u%u";

static void report_motors(void)
{
    MotorStats stats;
    motor_stats(&stats);
    if (trace_flags & 2)
        trace_output(log_trigger, stats.triggers.produced, stats.triggers.consumed,
                     stats.triggers.underruns);
    if (trace_flags & 2)
        trace_output(log_grip, stats.grips.produced, stats.grips.consumed, stats.grips.underruns);
}

void haptics_update(Inputs *inputs, uint32_t elapsed)
{
    process_pulses();
    if (!link_state()->charging) {
        cancel_pulse();
        return;
    }

    Controls *controls = &inputs->controls;
    set_stream_inputs(controls->lt, controls->rt);
    if (engine.paused == 1) {
        if (ticks() - engine.pause_start <= 250)
            return;
        engine.paused = 0;
    }
    stream_tick();

    /* Catch up at most eight 1 ms frames, two samples per motor per frame. */
    uint8_t steps = elapsed > 8 ? 8 : elapsed;
    uint8_t lt_mode = active_trigger(engine.trigger[0].mode);
    uint8_t rt_mode = active_trigger(engine.trigger[1].mode);
    uint8_t left_mode = active_grip(engine.grip[0].mode);
    uint8_t right_mode = active_grip(engine.grip[1].mode);
    MappedControls *mapped = &controls->mapped;
    while (steps--) {
        uint8_t lt[2], rt[2], left[2], right[2];
        uint8_t low = mapped->left, high = mapped->right;
        update_triggers(mapped->status[0], mapped->status[1], controls->lt, controls->rt, lt, rt);
        update_grips(low, high, controls->lt, controls->rt, inputs->feedback_active, engine.locked,
                     left, right);
        record_haptics(lt_mode, rt_mode, left_mode, right_mode, lt, rt, left, right, 2);
        pulse_tick();
    }

    report_ms += elapsed;
    if (report_ms >= 1000) {
        report_ms = 0;
        report_motors();
    }

    uint8_t lt = engine.trigger[0].mode, rt = engine.trigger[1].mode;
    bool left_enabled = lt == TRIGGER_PROGRAM || lt == TRIGGER_EFFECT;
    bool right_enabled = rt == TRIGGER_PROGRAM || rt == TRIGGER_EFFECT;
    if (left_enabled)
        mapped->lt = trigger_engaged(0, controls->lt);
    if (right_enabled)
        mapped->rt = trigger_engaged(1, controls->rt);
}

uint8_t pulse_locked(void)
{
    return engine.locked != 0;
}

void reload_effects(uint8_t group)
{
    const HapticProfile *profile = haptic_profile();
    if (group != UPDATE_TRIGGERS && group != UPDATE_ALL && group != UPDATE_GRIPS)
        return;

    if (group == UPDATE_ALL || group == UPDATE_TRIGGERS) {
        load_trigger(0, profile);
        load_trigger(1, profile);
    }
    if (group == UPDATE_GRIPS || group == UPDATE_ALL) {
        load_grip(0, profile);
        load_grip(1, profile);
    }

    /* Preview a grip edit for 50 ms. A full profile reload is silent. */
    if (group != UPDATE_GRIPS)
        return;
    uint8_t left = profile->grips[0].level;
    uint8_t right = profile->grips[1].level;
    engine.left = left;
    engine.right = right;
    engine.remaining = 50;
    set_grip_levels(left, right);
}
