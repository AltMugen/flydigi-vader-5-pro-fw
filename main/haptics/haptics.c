#include "haptics/haptics.h"
#include "haptics/channels.h"
#include "haptics/grips.h"
#include "haptics/notify.h"
#include "haptics/player.h"
#include "haptics/required.h"
#include "haptics/stats.h"
#include "haptics/motor_stream.h"
#include "haptics/triggers.h"
#include "base/clock.h"
#include "base/motors.h"
#include "base/trace.h"
#include <stdbool.h>
#include <string.h>

static HapticEngine engine;

enum { GRIP_PREVIEW_MS = 50 };

static void load_profile(const HapticProfile *profile)
{
    load_trigger(0, profile);
    load_trigger(1, profile);
    load_grip(0, profile);
    load_grip(1, profile);
}

void haptics_init(void)
{
    player_init();
    channels_init();
    load_profile(haptic_profile());
}

void test_grips(uint8_t left, uint8_t right)
{
    if (!has_grip_stream())
        drive_grips(left, right);
}

void reset_stream_inputs(void)
{
    motor_stream_set_thresholds(0, 0);
    motor_stream_set_inputs(0, 0);
}

void test_stream_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right)
{
    motor_stream_set_gains(lt, rt, left, right);
}

void stop_test_motors(void)
{
    stop_motors();
}

static bool maps_trigger(TriggerMode mode)
{
    return mode == TRIGGER_PROGRAM || mode == TRIGGER_EFFECT;
}

static TriggerMode active_trigger(TriggerMode mode)
{
    TriggerMode result = TRIGGER_OFF;
    if (maps_trigger(mode) || mode == TRIGGER_WAVE ||
        (mode == TRIGGER_STREAM && motor_stream_active()))
        result = mode;
    return result;
}

static GripMode active_grip(GripMode mode)
{
    if (mode == GRIP_WAVE)
        return GRIP_WAVE;
    if (mode == GRIP_STREAM)
        return GRIP_STREAM;
    return GRIP_OFF;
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
    motor_stream_set_inputs(controls->lt, controls->rt);
    if (engine.paused == 1) {
        if (ticks() - engine.pause_start <= 250)
            return;
        engine.paused = 0;
    }
    motor_stream_tick();

    /* Catch up at most eight 1 ms frames, two samples per motor per frame. */
    uint8_t steps = elapsed > 8 ? 8 : elapsed;
    TriggerMode lt_mode = active_trigger(trigger_mode(HAPTIC_LEFT));
    TriggerMode rt_mode = active_trigger(trigger_mode(HAPTIC_RIGHT));
    GripMode left_mode = active_grip(grip_mode(HAPTIC_LEFT));
    GripMode right_mode = active_grip(grip_mode(HAPTIC_RIGHT));
    MappedControls *mapped = &controls->mapped;
    while (steps--) {
        uint8_t trigger[SIDES][STEP_SAMPLES], grip[SIDES][STEP_SAMPLES];
        const uint8_t rumble[SIDES] = {mapped->left, mapped->right};
        const uint8_t travel[SIDES] = {controls->lt, controls->rt};
        triggers_update(mapped->status, travel, trigger);
        grips_update(rumble, inputs->feedback_active, pulse_locked(), grip);
        record_haptics(lt_mode, rt_mode, left_mode, right_mode, trigger[LEFT], trigger[RIGHT],
                       grip[LEFT], grip[RIGHT], STEP_SAMPLES);
        notify_tick();
    }

    engine.report_ms += elapsed;
    if (engine.report_ms >= 1000) {
        engine.report_ms = 0;
        report_motors();
    }

    if (maps_trigger(trigger_mode(HAPTIC_LEFT)))
        mapped->lt = player_latch(0, controls->lt);
    if (maps_trigger(trigger_mode(HAPTIC_RIGHT)))
        mapped->rt = player_latch(1, controls->rt);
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

    /* A grip edit is played back briefly. A full profile reload is silent. */
    if (group == UPDATE_GRIPS)
        notify_play(profile->grips[0].level, profile->grips[1].level, GRIP_PREVIEW_MS);
}
