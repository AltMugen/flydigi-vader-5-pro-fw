/* What the two trigger motors are given in a 1 ms step: the samples of a
 * program's waveform, or a duty that follows the grips' rumble. */
#include "haptics/triggers.h"
#include "base/ram_code.h"
#include "haptics/attenuation.h"
#include "haptics/channels.h"
#include "haptics/source_policy.h"
#include "haptics/motor_stream.h"
#include "haptics/units.h"
#include "base/motors.h"
#include <stddef.h>
#include <string.h>

enum {
    STEPS_AHEAD = 3,     /* the steps queued in advance when a waveform starts */
    DUTY_BOOST = 100,    /* added to a duty while a channel starts */
    DUTY_BOOST_STEPS = 3, /* existing BA duty startup, 1 ms steps */
    V2_BOOST_STEPS = 30, /* 7.1.5.4 had three 10 ms duty updates */
    V2_DUTY_MIN = 30, /* factory 7.1.5.4 RAM table 0x2000034c */
    V2_DUTY_MAX = 90
};

/* A duty channel's start-up boost, for each side. filter_duty() keeps it. */
static struct {
    uint8_t boost[SIDES]; /* steps left that still take the boost */
    bool running[SIDES];  /* the channel was given a duty on the step before */
    bool native[SIDES];   /* last nonzero duty came from independent V2 */
} duty;

/* Each TRIGGER_WAVE motor follows its own grip above the travel threshold. */
static uint8_t trigger_duty(Side side, uint8_t left, uint8_t right, uint8_t value,
                            uint8_t threshold)
{
    if (side >= SIDES)
        return 0;
    uint8_t level = side ? right : left;
    if (level < 5 || value < threshold)
        return 0;
    uint32_t duty_percent = 20 + level * 110 / 255;
    return duty_percent * 90 / 100;
}

/* Exact nonzero factory 7.1.5.4 V2 transfer (0x0800f188). Apply it
 * to the already curve-mapped intensity, not to the physical trigger travel.
 * A zero is a hard stop, never the nonzero motor-start floor. */
static uint8_t direct_trigger_duty(uint8_t level)
{
    if (!level)
        return 0;
    uint32_t amplitude = V2_DUTY_MIN + (V2_DUTY_MAX - V2_DUTY_MIN) * level / 255;
    return amplitude * 9 / 10;
}

/* Adds DUTY_BOOST to the first duties after a channel starts, so the motor
 * gets going. */
static uint8_t filter_duty(Side side, uint8_t level, bool direct)
{
    if (side >= SIDES)
        return 0;
    if (level) {
        if (!duty.running[side]) {
            duty.running[side] = true;
            duty.boost[side] = direct ? V2_BOOST_STEPS : DUTY_BOOST_STEPS;
        }
        /* A source change while spinning does not restart the boost. On
         * returning to BA, any remaining V2 boost is bounded by the legacy
         * three-step budget, rather than inheriting the longer V2 interval. */
        if (!direct && duty.boost[side] > DUTY_BOOST_STEPS)
            duty.boost[side] = DUTY_BOOST_STEPS;
        duty.native[side] = direct;
        if (duty.boost[side]) {
            --duty.boost[side];
            uint16_t value = level + DUTY_BOOST;
            if (value > 255)
                return 255;
            return value;
        }
        return level;
    }
    duty.boost[side] = 0;
    duty.running[side] = false;
    duty.native[side] = false;
    return 0;
}

/* Drives the sides that play a duty, and reports the duty in place of their
 * samples. */
static void drive_duties(const bool on[SIDES], const uint8_t level[SIDES],
                         const uint8_t travel[SIDES], bool direct, uint8_t out[SIDES][STEP_SAMPLES])
{
    for (Side side = LEFT; side < SIDES; ++side) {
        if (!on[side]) {
            /* Leaving WAVE ends a V2 duty run. Do not retain its boost when
             * a later WAVE mode starts. Pure legacy mode behavior is kept. */
            if (direct || duty.native[side]) {
                duty.running[side] = duty.native[side] = false;
                duty.boost[side] = 0;
            }
            continue;
        }
        uint8_t value = direct ? direct_trigger_duty(level[side]) :
            trigger_duty(side, level[LEFT], level[RIGHT], travel[side], trigger_threshold(side));
        value = filter_duty(side, value, direct);
        drive_trigger(side, value);
        memset(out[side], value, STEP_SAMPLES);
    }
}

static inline bool uses_player(TriggerMode mode)
{
    return mode == TRIGGER_PROGRAM || mode == TRIGGER_EFFECT;
}

/* Queues count samples for each trigger. A trigger that does not play takes the
 * center value, so the two stay in step. */
static void queue_samples(const uint8_t *left, const uint8_t *right, bool play_l, bool play_r,
                          uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i)
        trigger_sample(play_l ? left[i] : SAMPLE_CENTER, play_r ? right[i] : SAMPLE_CENTER);
}

/* What the triggers do in this step. triggers_update() works it out once. */
typedef struct {
    bool player[SIDES]; /* the side plays a program's waveform */
    bool duty[SIDES];   /* the side takes a duty, and no samples */
    /* The travel the end stop is judged by: 0 for a side that takes a duty,
     * which is not attenuated. */
    uint8_t position[SIDES];
} TriggerStep;

/* A step of the players as it goes to the motors: silence for a side without
 * a program, and less amplitude near the end stop. */
static RAM_CODE void shape_samples(const TriggerStep *step, uint8_t raw[SIDES][STEP_SAMPLES],
                                   uint8_t out[SIDES][STEP_SAMPLES])
{
    for (Side side = LEFT; side < SIDES; ++side) {
        for (unsigned i = 0; i < STEP_SAMPLES; ++i)
            out[side][i] = step->player[side] ? raw[side][i] : SAMPLE_CENTER;
        attenuate(out[side], end_stop_gain(step->position[side]), STEP_SAMPLES);
    }
}

static void queue_step(const TriggerStep *step, uint8_t samples[SIDES][STEP_SAMPLES])
{
    queue_samples(samples[LEFT], samples[RIGHT], !step->duty[LEFT], !step->duty[RIGHT],
                  STEP_SAMPLES);
}

static TriggerStep plan_step(const uint8_t travel[SIDES])
{
    TriggerStep step;
    for (Side side = LEFT; side < SIDES; ++side) {
        TriggerMode mode = trigger_mode(side);
        step.player[side] = uses_player(mode);
        step.duty[side] = mode == TRIGGER_WAVE;
        step.position[side] = step.duty[side] ? 0 : travel[side];
    }
    return step;
}

/* Renders and queues the steps after this one. They are not reported. */
static void queue_ahead(const TriggerStep *step, const uint8_t travel[SIDES])
{
    for (uint8_t ahead = 0; ahead < STEPS_AHEAD; ++ahead) {
        uint8_t raw[SIDES][STEP_SAMPLES], samples[SIDES][STEP_SAMPLES];
        player_render(travel, raw);
        shape_samples(step, raw, samples);
        queue_step(step, samples);
    }
}

RAM_CODE void triggers_update_direct(const uint8_t level[SIDES], const uint8_t travel[SIDES],
                                     bool direct, uint8_t out[SIDES][STEP_SAMPLES])
{
    const TriggerStep step = plan_step(travel);
    /* Stream packets supply their own samples. The players go on without being
     * heard, and the duty channels still run locally. */
    bool streaming = motor_stream_active();

    uint8_t raw[SIDES][STEP_SAMPLES];
    bool started = false;
    if (step.player[LEFT] || step.player[RIGHT])
        started = player_render(travel, raw);
    else
        memset(raw, SAMPLE_CENTER, sizeof raw);
    if (haptic_triggers_off()) {
        /* Keep the program and latch logic advancing, but no trigger PWM. */
        memset(out, SAMPLE_CENTER, SIDES * STEP_SAMPLES);
        triggers_silence();
        return;
    }
    shape_samples(&step, raw, out);

    if (!streaming) {
        if (started)
            stop_triggers();
        if (!step.duty[LEFT] || !step.duty[RIGHT])
            queue_step(&step, out);
        if (started)
            queue_ahead(&step, travel);
    }
    drive_duties(step.duty, level, travel, direct, out);
    /* A stream on the opposite side must not keep an OFF motor's last PWM. */
    if (streaming)
        for (Side side = LEFT; side < SIDES; ++side)
            if (trigger_mode(side) == TRIGGER_OFF)
                drive_trigger(side, 0);
}

void triggers_update(const uint8_t level[SIDES], const uint8_t travel[SIDES],
                     uint8_t out[SIDES][STEP_SAMPLES])
{
    triggers_update_direct(level, travel, false, out);
}

void triggers_silence(void)
{
    memset(&duty, 0, sizeof duty);
    stop_triggers();
}

void triggers_write(const uint8_t *left, const uint8_t *right, uint32_t count)
{
    if (haptic_triggers_off() || (!left && !right) || !count)
        return;
    queue_samples(left, right, left != NULL, right != NULL, count);
}
