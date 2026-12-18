#include "stream.h"
#include "motor.h"
#include <stdbool.h>
#include <stddef.h>
#include "driver/delay.h"

static uint32_t last_packet;
static uint8_t active;
static uint8_t lt_input, rt_input;
static uint8_t lt_stream, rt_stream;
static uint8_t lt_threshold = 6, rt_threshold = 6;
static uint8_t lt_gain = 64, rt_gain = 64, left_gain = 64, right_gain = 64;
static uint8_t last_trigger_l = 128, last_trigger_r = 128, last_grip_l = 128, last_grip_r = 128;

static uint8_t sample(uint8_t level, uint8_t gain)
{
    int value = 128 + (level - 128) * gain / 64;
    if (value < 0)
        return 0;
    if (value > 255)
        return 255;
    return value;
}

/* Reduce the trigger output from 100% to 70% over the last 15 counts of travel. */
static uint32_t end_stop_gain(uint8_t position)
{
    if (position <= 240)
        return 100;
    if (position >= 255)
        return 70;
    return 100 - (uint32_t)(position - 240) * 30 / 15;
}

static void attenuate(uint8_t *samples, uint32_t percent)
{
    if (percent != 100) {
        for (uint8_t i = 0; i < 8; ++i) {
            int value = (samples[i] - 128) * (int)percent / 100 + 128;
            if (value > 255)
                value = 255;
            if (value < 0)
                value = 0;
            samples[i] = value;
        }
    }
}

/* After the flags, each group has one shared trigger sample and two grip samples. */
void stream_motor_packet(const uint8_t *data)
{
    uint8_t flags = data[0];
    uint8_t side = flags & 3;
    bool triggers = (flags >> 2) & 1;
    struct { bool lt, rt; } channels = {triggers, triggers};
    if (triggers) {
        channels.lt = lt_stream && (side == 0 || side == 2);
        channels.rt = rt_stream && (side == 1 || side == 2);
    }
    bool left = (flags >> 3) & 1;
    bool right = (flags >> 4) & 1;
    if (!active) {
        last_trigger_l = 128;
        last_trigger_r = 128;
        last_grip_l = 128;
        last_grip_r = 128;
    }

    uint8_t lt[8], rt[8], grip_l[8], grip_r[8];
    uint8_t lt_pos = lt_input;
    uint8_t lt_min = lt_threshold;
    uint8_t rt_pos = rt_input;
    uint8_t rt_min = rt_threshold;
    for (uint8_t i = 0; i < 8; ++i) {
        uint8_t trigger = data[1 + 3 * i];
        lt[i] = channels.lt && lt_pos >= lt_min ? sample(trigger, lt_gain) : 128;
        rt[i] = channels.rt && rt_pos >= rt_min ? sample(trigger, rt_gain) : 128;
        grip_l[i] = sample(data[2 + 3 * i], left_gain);
        grip_r[i] = sample(data[3 + 3 * i], right_gain);
    }

    uint32_t lscale = end_stop_gain(lt_pos);
    uint32_t rscale = end_stop_gain(rt_pos);
    attenuate(lt, lscale);
    attenuate(rt, rscale);

    /* Insert a midpoint before each sample, carrying the last frame across packets. */
    if (flags & 0x80) {
        uint8_t lt2[16], rt2[16], left2[16], right2[16];
        for (uint8_t i = 0; i < 8; ++i) {
            lt2[2 * i] = (last_trigger_l + lt[i]) >> 1;
            rt2[2 * i] = (last_trigger_r + rt[i]) >> 1;
            left2[2 * i] = (last_grip_l + grip_l[i]) >> 1;
            right2[2 * i] = (last_grip_r + grip_r[i]) >> 1;
            lt2[2 * i + 1] = last_trigger_l = lt[i];
            rt2[2 * i + 1] = last_trigger_r = rt[i];
            left2[2 * i + 1] = last_grip_l = grip_l[i];
            right2[2 * i + 1] = last_grip_r = grip_r[i];
        }
        write_trigger_samples(channels.lt ? lt2 : NULL, channels.rt ? rt2 : NULL,
                              (channels.lt || channels.rt) ? 16 : 0);
        write_grip_samples(left ? left2 : NULL, right ? right2 : NULL,
                           (left || right) ? 16 : 0);
    } else {
        write_trigger_samples(channels.lt ? lt : NULL, channels.rt ? rt : NULL,
                              (channels.lt || channels.rt) ? 8 : 0);
        write_grip_samples(left ? grip_l : NULL, right ? grip_r : NULL,
                           (left || right) ? 8 : 0);
        last_trigger_l = lt[7];
        last_trigger_r = rt[7];
        last_grip_l = grip_l[7];
        last_grip_r = grip_r[7];
    }
    last_packet = ticks();
    active = 1;
}

void set_stream_inputs(uint8_t lt, uint8_t rt)
{
    lt_input = lt;
    rt_input = rt;
}

void set_stream_thresholds(uint8_t lt, uint8_t rt)
{
    lt_threshold = lt;
    rt_threshold = rt;
}

void set_stream_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right)
{
    lt_gain = lt;
    rt_gain = rt;
    left_gain = left;
    right_gain = right;
}

void enable_trigger_stream(uint8_t side, uint8_t enabled)
{
    if (side == 0)
        lt_stream = !!enabled;
    else
        rt_stream = !!enabled;
}

uint8_t motor_stream_active(void)
{
    return active;
}

void stream_tick(void)
{
    if (active && (uint32_t)(ticks() - last_packet) >= 50)
        active = 0;
}
