#include "haptics/stats.h"
#include "base/ram_code.h"
#include "haptics/channels.h"
#include "haptics/units.h"

/* Counters for the host's diagnostics. Each stops at 255, and nothing
 * clears them before the next start. */
static struct {
    /* The 1 ms frames each side has played in each mode. */
    uint8_t trigger_counts[2][TRIGGER_MODES], grip_counts[2][GRIP_MODES];
    uint8_t accepted, ignored; /* motor stream packets */
    /* The largest swing from SAMPLE_CENTER sent to each motor. */
    uint8_t peak_lt, peak_rt, peak_left, peak_right;
} stats;

static void increment(uint8_t *count)
{
    if (*count != UINT8_MAX)
        ++*count;
}

static uint8_t amplitude(const uint8_t *samples, uint8_t count)
{
    uint8_t peak = 0;
    if (!samples)
        return 0;
    for (uint8_t i = 0; i < count; ++i) {
        uint8_t sample = samples[i];
        uint8_t value = sample >= SAMPLE_CENTER ? sample - SAMPLE_CENTER : SAMPLE_CENTER - sample;
        if (value > peak)
            peak = value;
    }
    return peak;
}

static void update_peak(uint8_t *peak, const uint8_t *samples, uint8_t count)
{
    uint8_t value = amplitude(samples, count);
    if (value > *peak)
        *peak = value;
}

RAM_CODE void record_haptics(uint8_t lt_mode, uint8_t rt_mode, uint8_t left_mode,
                             uint8_t right_mode, const uint8_t *lt, const uint8_t *rt,
                             const uint8_t *left, const uint8_t *right, uint8_t count)
{
    if (lt_mode < TRIGGER_MODES)
        increment(&stats.trigger_counts[0][lt_mode]);
    if (rt_mode < TRIGGER_MODES)
        increment(&stats.trigger_counts[1][rt_mode]);
    if (left_mode < GRIP_MODES)
        increment(&stats.grip_counts[0][left_mode]);
    if (right_mode < GRIP_MODES)
        increment(&stats.grip_counts[1][right_mode]);
    update_peak(&stats.peak_lt, lt, count);
    update_peak(&stats.peak_rt, rt, count);
    update_peak(&stats.peak_left, left, count);
    update_peak(&stats.peak_right, right, count);
}

void count_motor_packet(bool valid)
{
    if (valid)
        increment(&stats.accepted);
    else
        increment(&stats.ignored);
}

uint8_t haptics_report(uint8_t *out)
{
    if (!out)
        return 0;
    for (Side side = LEFT; side < SIDES; ++side)
        for (uint8_t i = 0; i < 5; ++i)
            out[side * 5 + i] = stats.trigger_counts[side][i];
    for (Side side = LEFT; side < SIDES; ++side)
        for (uint8_t i = 0; i < 3; ++i)
            out[10 + side * 3 + i] = stats.grip_counts[side][i];
    out[16] = stats.accepted;
    out[17] = stats.ignored;
    out[18] = stats.peak_lt;
    out[19] = stats.peak_rt;
    out[20] = stats.peak_left;
    out[21] = stats.peak_right;
    uint8_t lt = trigger_mode(LEFT) & 15, rt = trigger_mode(RIGHT) & 15;
    uint8_t left = grip_mode(LEFT) & 15, right = grip_mode(RIGHT) & 15;
    out[22] = lt << 4 | rt;
    out[23] = left << 4 | right;
    return 24;
}
