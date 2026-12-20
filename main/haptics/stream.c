#include "stream.h"
#include "attenuation.h"
#include "motor.h"
#include <stdbool.h>
#include <stddef.h>
#include "base/clock.h"

static uint32_t last_packet;
static uint8_t active;
static uint8_t lt_input, rt_input;
static uint8_t lt_stream, rt_stream;
static uint8_t lt_threshold = 6, rt_threshold = 6;
static uint8_t lt_gain = 64, rt_gain = 64;
static uint8_t last_trigger_l = 128, last_trigger_r = 128;

/* The first byte of a stream packet. */
enum {
    STREAM_SIDE = 0x03,        /* which trigger the samples are for: one of the three below */
    STREAM_TRIGGERS = 0x04,    /* the packet carries trigger samples */
    STREAM_INTERPOLATE = 0x80, /* play a midpoint before each sample */
};

enum { STREAM_LEFT, STREAM_RIGHT, STREAM_BOTH };

static uint8_t sample(uint8_t level, uint8_t gain)
{
    int value = 128 + (level - 128) * gain / 64;
    if (value < 0)
        return 0;
    if (value > 255)
        return 255;
    return value;
}

/* After the flags, each group has one shared trigger sample and two grip samples. */
void stream_motor_packet(const uint8_t *data)
{
    uint8_t flags = data[0];
    uint8_t side = flags & STREAM_SIDE;
    bool triggers = (flags & STREAM_TRIGGERS) != 0;
    struct {
        bool lt, rt;
    } channels = {triggers, triggers};
    if (triggers) {
        channels.lt = lt_stream && (side == STREAM_LEFT || side == STREAM_BOTH);
        channels.rt = rt_stream && (side == STREAM_RIGHT || side == STREAM_BOTH);
    }
    if (!active) {
        last_trigger_l = 128;
        last_trigger_r = 128;
    }

    uint8_t lt[8], rt[8];
    uint8_t lt_pos = lt_input;
    uint8_t lt_min = lt_threshold;
    uint8_t rt_pos = rt_input;
    uint8_t rt_min = rt_threshold;
    for (uint8_t i = 0; i < 8; ++i) {
        uint8_t trigger = data[1 + 3 * i];
        lt[i] = channels.lt && lt_pos >= lt_min ? sample(trigger, lt_gain) : 128;
        rt[i] = channels.rt && rt_pos >= rt_min ? sample(trigger, rt_gain) : 128;
    }

    attenuate_triggers(lt, rt, lt_pos, rt_pos, 8);

    /* Insert a midpoint before each sample, carrying the last frame across packets. */
    if (flags & STREAM_INTERPOLATE) {
        uint8_t lt2[16], rt2[16];
        for (uint8_t i = 0; i < 8; ++i) {
            lt2[2 * i] = (last_trigger_l + lt[i]) >> 1;
            rt2[2 * i] = (last_trigger_r + rt[i]) >> 1;
            lt2[2 * i + 1] = last_trigger_l = lt[i];
            rt2[2 * i + 1] = last_trigger_r = rt[i];
        }
        write_trigger_samples(channels.lt ? lt2 : NULL, channels.rt ? rt2 : NULL,
                              (channels.lt || channels.rt) ? 16 : 0);
    } else {
        write_trigger_samples(channels.lt ? lt : NULL, channels.rt ? rt : NULL,
                              (channels.lt || channels.rt) ? 8 : 0);
        last_trigger_l = lt[7];
        last_trigger_r = rt[7];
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
