#include "engine.h"
#include "channels.h"
#include "stats.h"
#include "stream.h"
#include "haptics/units.h"
#include "waveform.h"
#include "base/clock.h"
#include "base/motors.h"
#include "base/trace.h"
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
    grip_stream = 0;
    effects_init();
    memset(&overrides, 0, sizeof overrides);
    overrides.version = PROFILE_VERSION;
    memset(custom_trigger, 0, sizeof custom_trigger);
    memset(custom_grip, 0, sizeof custom_grip);
    for (uint8_t i = 0; i < 2; ++i) {
        engine.trigger[i].mode = TRIGGER_WAVE;
        engine.trigger[i].start = 0;
        engine.trigger[i].gain = GAIN_UNITY;
        engine.trigger[i].threshold = 1;
        engine.grip[i].mode = GRIP_WAVE;
        engine.grip[i].gain = GAIN_UNITY;
    }
    load_profile(haptic_profile());
}

/* Goes back to what the profile says on each side of the target. */
static int clear_override(const Target *target)
{
    const HapticProfile *profile = haptic_profile();
    for (uint8_t i = 0; i < target->count; ++i) {
        uint8_t side = target->sides[i];
        if (target->grip) {
            custom_grip[side] = 0;
            overrides.grips[side].mode = GRIP_OFF;
            overrides.grips[side].level = 0;
            load_grip(side, profile);
        } else {
            custom_trigger[side] = 0;
            TriggerEffect *effect = &overrides.triggers[side];
            effect->mode = TRIGGER_OFF;
            memset(effect->parameters, 0, sizeof effect->parameters);
            load_trigger(side, profile);
        }
    }
    return HAPTIC_OK;
}

/* An override is kept only once the channel has taken the effect. */
static int override_grip(uint8_t channel, const Target *target, uint8_t mode,
                         const uint8_t *parameters, uint8_t size)
{
    if (mode != GRIP_STREAM)
        return HAPTIC_BAD_MODE;
    if (!parameters || check_parameters(true, mode, size) != HAPTIC_OK)
        return HAPTIC_TOO_SHORT;

    int result = set_effect(channel, mode, parameters, size);
    if (result)
        return result;

    for (uint8_t i = 0; i < target->count; ++i) {
        uint8_t side = target->sides[i];
        custom_grip[side] = 1;
        overrides.grips[side].mode = mode;
        overrides.grips[side].level = parameters[0];
    }
    return HAPTIC_OK;
}

static int override_trigger(uint8_t channel, const Target *target, uint8_t mode,
                            const uint8_t *parameters, uint8_t size)
{
    if (mode != TRIGGER_STREAM && mode != TRIGGER_EFFECT)
        return HAPTIC_BAD_MODE;
    if (!parameters || check_parameters(false, mode, size) != HAPTIC_OK)
        return HAPTIC_TOO_SHORT;

    int result = set_effect(channel, mode, parameters, size);
    if (result)
        return result;

    for (uint8_t i = 0; i < target->count; ++i) {
        uint8_t side = target->sides[i];
        custom_trigger[side] = 1;
        TriggerEffect *effect = &overrides.triggers[side];
        effect->mode = mode;
        memset(effect->parameters, 0, sizeof effect->parameters);
        size_t length = size < sizeof effect->parameters ? size : sizeof effect->parameters;
        memcpy(effect->parameters, parameters, length);
    }
    return HAPTIC_OK;
}

/* Mode 0 ends an override, whichever motors the channel names. */
int override_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters, uint8_t size)
{
    Target target;
    if (!parse_channel(channel, &target))
        return HAPTIC_BAD_CHANNEL;
    if (!mode)
        return clear_override(&target);
    if (target.grip)
        return override_grip(channel, &target, mode, parameters, size);
    return override_trigger(channel, &target, mode, parameters, size);
}

const HapticProfile *haptic_overrides(void)
{
    overrides.version = PROFILE_VERSION;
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

static void pulse(uint8_t left, uint8_t right, uint16_t duration)
{
    engine.left = left;
    engine.right = right;
    engine.remaining = duration;
    set_grip_levels(left, right);
}

typedef struct {
    uint8_t left, right; /* grip levels */
    uint16_t ms;
} Burst;

/* A notification is a strong burst and a weaker one that takes over
 * SECOND_BURST_MS after the first began. Nothing else may pulse the grips
 * until the second has ended. */
typedef struct {
    Burst first, second;
} Notification;

enum { SECOND_BURST_MS = 50 };

static const Notification long_notification = {{190, 200, 400}, {75, 85, 350}};
static const Notification short_notification = {{165, 171, 200}, {65, 71, 150}};

static void play_burst(const Burst *burst)
{
    pulse(burst->left, burst->right, burst->ms);
}

void start_long_pulse(void)
{
    engine.locked = 1;
    engine.playing = false;
    engine.long_delay = SECOND_BURST_MS;
    engine.short_delay = 0;
    play_burst(&long_notification.first);
}

void start_short_pulse(void)
{
    engine.locked = 1;
    engine.playing = false;
    engine.short_delay = SECOND_BURST_MS;
    engine.long_delay = 0;
    play_burst(&short_notification.first);
}

static bool maps_trigger(uint8_t mode)
{
    return mode == TRIGGER_PROGRAM || mode == TRIGGER_EFFECT;
}

static uint8_t active_trigger(int mode)
{
    uint8_t result = TRIGGER_OFF;
    if (maps_trigger(mode) || mode == TRIGGER_WAVE ||
        (mode == TRIGGER_STREAM && motor_stream_active()))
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
        play_burst(&long_notification.second);
    if (engine.short_delay && !--engine.short_delay)
        play_burst(&short_notification.second);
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

void haptics_update(Inputs *inputs, uint32_t elapsed, bool active)
{
    process_pulses();
    if (!active) {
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
        update_grips(low, high, inputs->feedback_active, engine.locked, left, right);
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
