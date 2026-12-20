#include "motor.h"
#include "attenuation.h"
#include "channels.h"
#include "engine.h"
#include "stream.h"
#include "base/motors.h"
#include <stdbool.h>
#include <stddef.h>

/* A duty channel's start-up boost, for each side. filter_duty() keeps it. */
static struct {
    uint8_t boost[2];   /* passes left that still take the boost */
    uint8_t running[2]; /* the channel was given a duty on the pass before */
} duty;

/* The duty a trigger motor takes for the rumble levels of the two grips. A
 * side follows its own level and falls back to the other one's when its own
 * is 0. Not inlined, like filter_duty(): the emulator tests call each one by
 * name and put their own in its place under update_triggers(). */
__attribute__((noinline)) uint8_t trigger_duty(uint8_t side, uint8_t left, uint8_t right,
                                               uint8_t value, uint8_t threshold)
{
    uint8_t level = left;
    if (side) {
        if (right)
            level = right;
    } else if (!level) {
        level = right;
    }
    if (side > 1 || level < 5 || value < threshold)
        return 0;
    uint32_t duty_percent = 20 + level * 110 / 255;
    return duty_percent * 90 / 100;
}

/* Adds 100 to the first three duties after a channel starts, so the motor
 * gets going. */
__attribute__((noinline)) uint8_t filter_duty(uint8_t side, uint8_t level)
{
    if (side > 1)
        return 0;
    if (level) {
        if (!duty.running[side]) {
            duty.running[side] = 1;
            duty.boost[side] = 3;
        }
        if (duty.boost[side]) {
            --duty.boost[side];
            uint16_t value = level + 100;
            if (value > 255)
                return 255;
            return value;
        }
        return level;
    }
    duty.boost[side] = 0;
    duty.running[side] = 0;
    return 0;
}

static void drive_triggers(uint8_t lt_on, uint8_t rt_on, uint8_t left, uint8_t right, uint8_t lt,
                           uint8_t rt, uint8_t lt_threshold, uint8_t rt_threshold, uint8_t *lt_out,
                           uint8_t *rt_out)
{
    if (lt_on) {
        uint8_t level = trigger_duty(0, left, right, lt, lt_threshold);
        level = filter_duty(0, level);
        drive_trigger(0, level);
        lt_out[0] = lt_out[1] = level;
    }
    if (rt_on) {
        uint8_t level = trigger_duty(1, left, right, rt, rt_threshold);
        level = filter_duty(1, level);
        drive_trigger(1, level);
        rt_out[0] = rt_out[1] = level;
    }
}

void load_trigger_program(uint8_t side, const TriggerProgram *program)
{
    load_effect(side, program);
}

void trigger_reset(uint8_t side)
{
    reset_effect(side);
}

static inline bool uses_effect(uint8_t mode)
{
    return mode == TRIGGER_PROGRAM || mode == TRIGGER_EFFECT;
}

/* Queues count samples for each trigger. A trigger that does not play takes the
 * center value, so the two stay in step. */
static void queue_samples(const uint8_t *left, const uint8_t *right, bool play_l, bool play_r,
                          uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i)
        trigger_sample(play_l ? left[i] : 128, play_r ? right[i] : 128);
}

void update_triggers(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt, uint8_t *lt_out,
                     uint8_t *rt_out)
{
    uint8_t lm = trigger_mode(0), rm = trigger_mode(1);
    bool effect_l = uses_effect(lm), effect_r = uses_effect(rm);
    bool playing = effect_l || effect_r;
    bool duty_l = lm == TRIGGER_WAVE, duty_r = rm == TRIGGER_WAVE;
    bool streaming = motor_stream_active();
    uint8_t threshold[2] = {trigger_threshold(0), trigger_threshold(1)};

    uint8_t raw_l[2], raw_r[2], grip_l[2], grip_r[2];
    uint8_t started = 0;
    if (playing) {
        started = render_effect(lt, rt, raw_l, raw_r, grip_l, grip_r);
    } else {
        raw_l[0] = raw_l[1] = 128;
        raw_r[0] = raw_r[1] = 128;
    }

    uint8_t l[2], r[2];
    for (uint8_t i = 0; i < 2; ++i) {
        l[i] = effect_l ? raw_l[i] : 128;
        r[i] = effect_r ? raw_r[i] : 128;
    }
    uint8_t travel_l = duty_l ? 0 : lt, travel_r = duty_r ? 0 : rt;
    attenuate_triggers(l, r, travel_l, travel_r, 2);
    lt_out[0] = l[0];
    lt_out[1] = l[1];
    rt_out[0] = r[0];
    rt_out[1] = r[1];

    /* Stream packets supply their own samples. Duty channels still run locally. */
    if (streaming) {
        drive_triggers(duty_l, duty_r, left, right, lt, rt, threshold[0], threshold[1], lt_out,
                       rt_out);
        return;
    }

    uint8_t prime = 0;
    if (started)
        prime = 1;
    bool play_l = !duty_l;
    bool play_r = !duty_r;
    if (prime == 1) {
        stop_triggers();
        if (play_l || play_r) {
            queue_samples(l, r, play_l, play_r, 2);

            /* Preload three more pairs. Only the first pair goes in the report. */
            for (uint8_t pair = 0; pair < 3; ++pair) {
                if (playing)
                    render_effect(lt, rt, raw_l, raw_r, grip_l, grip_r);
                for (uint8_t i = 0; i < 2; ++i) {
                    uint8_t x = effect_l ? raw_l[i] : 128;
                    uint8_t y = effect_r ? raw_r[i] : 128;
                    uint32_t lg = end_stop_gain(travel_l), rg = end_stop_gain(travel_r);
                    attenuate(&x, lg, 1);
                    attenuate(&y, rg, 1);
                    queue_samples(&x, &y, play_l, play_r, 1);
                }
            }
        }
    } else if (play_l || play_r) {
        queue_samples(l, r, play_l, play_r, 2);
    }
    drive_triggers(duty_l, duty_r, left, right, lt, rt, threshold[0], threshold[1], lt_out, rt_out);
}

void write_trigger_samples(const uint8_t *left, const uint8_t *right, uint32_t count)
{
    if ((!left && !right) || !count)
        return;
    queue_samples(left, right, left != NULL, right != NULL, count);
}
