/* Trigger samples that a host sends in packets, instead of a program the
 * controller plays itself. */
#include "haptics/motor_stream.h"
#include "haptics/attenuation.h"
#include "haptics/triggers.h"
#include "haptics/units.h"
#include "base/clock.h"
#include <stddef.h>

enum {
    STREAM_GROUPS = 8,     /* sample groups in a packet */
    STREAM_GROUP_SIZE = 3, /* a group: one trigger sample, then two grip samples */
    STREAM_TIMEOUT_MS = 50 /* without a packet for this long the stream has ended */
};

/* One trigger's side of the stream. */
typedef struct {
    bool enabled;      /* the channel is in TRIGGER_STREAM; channels.c sets it */
    uint8_t input;     /* the trigger's travel, from motor_stream_set_inputs() */
    uint8_t threshold; /* below this travel the side is silent */
    uint8_t gain;      /* scales the samples; GAIN_UNITY leaves them as they are */
    uint8_t last;      /* the last sample of the packet before, to interpolate from */
} StreamTrigger;

#define STREAM_TRIGGER_AT_REST {.threshold = 6, .gain = GAIN_UNITY, .last = SAMPLE_CENTER}

static struct {
    uint32_t last_packet; /* ticks() at the latest packet */
    bool active;          /* a packet came within STREAM_TIMEOUT_MS */
    StreamTrigger trig[SIDES];
} stream = {.trig = {STREAM_TRIGGER_AT_REST, STREAM_TRIGGER_AT_REST}};

/* The first byte of a stream packet. */
enum {
    STREAM_SIDE = 0x03,        /* which trigger the samples are for: one of the three below */
    STREAM_TRIGGERS = 0x04,    /* the packet carries trigger samples */
    STREAM_INTERPOLATE = 0x80, /* play a midpoint before each sample */
};

/* STREAM_LEFT and STREAM_RIGHT are LEFT and RIGHT of Side. */
enum { STREAM_LEFT, STREAM_RIGHT, STREAM_BOTH };

static uint8_t sample(uint8_t level, uint8_t gain)
{
    int value = SAMPLE_CENTER + (level - SAMPLE_CENTER) * gain / GAIN_UNITY;
    if (value < 0)
        return 0;
    if (value > 255)
        return 255;
    return value;
}

/* A packet's samples for one side, as they go to the motor: scaled by the
 * side's gain, silent below its threshold, and with less amplitude near the
 * end stop. */
static void read_samples(const StreamTrigger *trigger, const uint8_t *groups, bool plays,
                         uint8_t out[STREAM_GROUPS])
{
    bool audible = plays && trigger->input >= trigger->threshold;
    for (uint8_t i = 0; i < STREAM_GROUPS; ++i) {
        uint8_t level = groups[STREAM_GROUP_SIZE * i];
        out[i] = audible ? sample(level, trigger->gain) : SAMPLE_CENTER;
    }
    attenuate(out, end_stop_gain(trigger->input), STREAM_GROUPS);
}

/* After the flags, each group has one shared trigger sample and two grip samples. */
void motor_stream_play(const uint8_t *data)
{
    uint8_t flags = data[0];
    uint8_t which = flags & STREAM_SIDE;
    bool plays[SIDES];
    uint8_t samples[SIDES][STREAM_GROUPS];
    for (Side side = LEFT; side < SIDES; ++side) {
        StreamTrigger *trigger = &stream.trig[side];
        plays[side] = (flags & STREAM_TRIGGERS) && trigger->enabled &&
                      (which == side || which == STREAM_BOTH);
        if (!stream.active)
            trigger->last = SAMPLE_CENTER;
        read_samples(trigger, &data[1], plays[side], samples[side]);
    }
    bool any = plays[LEFT] || plays[RIGHT];

    /* Insert a midpoint before each sample, carrying the last frame across packets. */
    if (flags & STREAM_INTERPOLATE) {
        uint8_t doubled[SIDES][2 * STREAM_GROUPS];
        for (Side side = LEFT; side < SIDES; ++side) {
            StreamTrigger *trigger = &stream.trig[side];
            for (uint8_t i = 0; i < STREAM_GROUPS; ++i) {
                doubled[side][2 * i] = (trigger->last + samples[side][i]) >> 1;
                doubled[side][2 * i + 1] = trigger->last = samples[side][i];
            }
        }
        triggers_write(plays[LEFT] ? doubled[LEFT] : NULL, plays[RIGHT] ? doubled[RIGHT] : NULL,
                       any ? 2 * STREAM_GROUPS : 0);
    } else {
        triggers_write(plays[LEFT] ? samples[LEFT] : NULL, plays[RIGHT] ? samples[RIGHT] : NULL,
                       any ? STREAM_GROUPS : 0);
        for (Side side = LEFT; side < SIDES; ++side)
            stream.trig[side].last = samples[side][STREAM_GROUPS - 1];
    }
    stream.last_packet = ticks();
    stream.active = true;
}

void motor_stream_set_inputs(uint8_t lt, uint8_t rt)
{
    stream.trig[LEFT].input = lt;
    stream.trig[RIGHT].input = rt;
}

void motor_stream_set_thresholds(uint8_t lt, uint8_t rt)
{
    stream.trig[LEFT].threshold = lt;
    stream.trig[RIGHT].threshold = rt;
}

void motor_stream_set_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right)
{
    stream.trig[LEFT].gain = lt;
    stream.trig[RIGHT].gain = rt;
}

void motor_stream_enable(Side side, bool enabled)
{
    stream.trig[side == LEFT ? LEFT : RIGHT].enabled = enabled;
}

bool motor_stream_active(void)
{
    return stream.active;
}

void motor_stream_tick(void)
{
    if (stream.active && (uint32_t)(ticks() - stream.last_packet) >= STREAM_TIMEOUT_MS)
        stream.active = false;
}
