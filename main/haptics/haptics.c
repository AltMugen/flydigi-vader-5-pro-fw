#include "haptics/haptics.h"
#include "base/ram_code.h"
#include "haptics/channels.h"
#include "haptics/source_policy.h"
#include "haptics/grips.h"
#include "haptics/notify.h"
#include "haptics/player.h"
#include "haptics/required.h"
#include "haptics/stats.h"
#include "haptics/motor_stream.h"
#include "haptics/triggers.h"
#include "base/motors.h"
#include "base/trace.h"
#include <stdbool.h>
#include <string.h>

/* haptics_update()'s own state. */
static struct {
    uint32_t report_ms; /* ms since the motor statistics were last traced */
} engine;

enum { GRIP_PREVIEW_MS = 50, REPORT_MS = 1000 };

static void load_profile(const HapticProfile *profile)
{
    load_trigger(LEFT, profile);
    load_trigger(RIGHT, profile);
    load_grip(LEFT, profile);
    load_grip(RIGHT, profile);
}

void haptics_init(void)
{
    player_init();
    channels_init();
    load_profile(haptic_profile());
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
    return GRIP_OFF;
}

static const char log_grip[] = "RT g p%u c%u u%u";
static const char log_trigger[] = "RT t p%u c%u u%u";

/* Traces the motor counters once a second. */
static void report_motors(uint32_t elapsed)
{
    engine.report_ms += elapsed;
    if (engine.report_ms < REPORT_MS)
        return;
    engine.report_ms = 0;

    MotorStats stats;
    motor_stats(&stats);
    if (trace_wanted(TRACE_MOTORS))
        trace_output(log_trigger, stats.triggers.produced, stats.triggers.consumed,
                     stats.triggers.underruns);
    if (trace_wanted(TRACE_MOTORS))
        trace_output(log_grip, stats.grips.produced, stats.grips.consumed, stats.grips.underruns);
}

RAM_CODE void haptics_update(Controls *controls, const Feedback *feedback, uint32_t elapsed,
                             bool active)
{
    notify_take_requests();
    if (!active) {
        notify_cancel();
        triggers_silence();
        return;
    }

    motor_stream_set_inputs(controls->lt, controls->rt);
    motor_stream_tick();

    /* Catch up at most eight 1 ms frames, two samples per motor per frame. */
    uint8_t steps = elapsed > 8 ? 8 : elapsed;
    TriggerMode lt_mode = haptic_triggers_off() ? TRIGGER_OFF : active_trigger(trigger_mode(LEFT));
    TriggerMode rt_mode = haptic_triggers_off() ? TRIGGER_OFF : active_trigger(trigger_mode(RIGHT));
    GripMode left_mode = active_grip(grip_mode(LEFT));
    GripMode right_mode = active_grip(grip_mode(RIGHT));
    MappedControls *mapped = &controls->mapped;
    while (steps--) {
        uint8_t trigger[SIDES][STEP_SAMPLES], grip[SIDES][STEP_SAMPLES];
        const uint8_t rumble[SIDES] = {mapped->left, mapped->right};
        const uint8_t travel[SIDES] = {controls->lt, controls->rt};
        triggers_update_direct(mapped->status, travel, feedback->direct_triggers, trigger);
        grips_update(rumble, feedback->active, notify_locked(), grip);
        record_haptics(lt_mode, rt_mode, left_mode, right_mode, trigger[LEFT], trigger[RIGHT],
                       grip[LEFT], grip[RIGHT], STEP_SAMPLES);
        notify_tick();
    }

    report_motors(elapsed);

    if (maps_trigger(trigger_mode(LEFT)))
        mapped->lt = player_latch(LEFT, controls->lt);
    if (maps_trigger(trigger_mode(RIGHT)))
        mapped->rt = player_latch(RIGHT, controls->rt);
}

void haptics_reload(HapticReload group)
{
    const HapticProfile *profile = haptic_profile();
    if (group != RELOAD_TRIGGERS && group != RELOAD_ALL && group != RELOAD_GRIPS)
        return;

    if (group == RELOAD_ALL || group == RELOAD_TRIGGERS) {
        load_trigger(LEFT, profile);
        load_trigger(RIGHT, profile);
    }
    if (group == RELOAD_GRIPS || group == RELOAD_ALL) {
        load_grip(LEFT, profile);
        load_grip(RIGHT, profile);
    }

    /* A grip edit is played back briefly. A full profile reload is silent. */
    if (group == RELOAD_GRIPS)
        notify_play(profile->grips[0].level, profile->grips[1].level, GRIP_PREVIEW_MS);
}
