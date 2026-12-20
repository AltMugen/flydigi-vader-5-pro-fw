#include "gyro.h"
#include "base/axis_math.h"
#include "base/ram_code.h"
#include <string.h>

enum { SAMPLE_MS = 4, SKIP_SAMPLES = 50, STARTUP_SAMPLES = 50, STABLE_MS = 3000 };

static inline void clear_axes(int16_t *output)
{
    if (output)
        memset(output, 0, 3 * sizeof *output);
}

/* Discard the first samples, then average the next 200 ms of gyro data. */
static inline void startup(GyroCalibration *gyro, const int16_t *raw, uint16_t ms)
{
    gyro->startup_ms += ms;
    if (gyro->startup_ms < SAMPLE_MS)
        return;
    gyro->startup_ms = 0;
    if (gyro->startup_count >= SKIP_SAMPLES) {
        for (unsigned i = 0; i < 3; ++i)
            gyro->startup_sum[i] += raw[i];
    }
    ++gyro->startup_count;
    if (gyro->startup_count >= SKIP_SAMPLES + STARTUP_SAMPLES) {
        for (unsigned i = 0; i < 3; ++i)
            gyro->bias_q8[i] = (int32_t)((int64_t)gyro->startup_sum[i] * 256 / STARTUP_SAMPLES);
        gyro->ready = 1;
    }
}

static inline void start_window(GyroCalibration *gyro, const int16_t *raw, uint16_t ms)
{
    gyro->stable_ms = ms;
    gyro->count = 1;
    for (unsigned i = 0; i < 3; ++i) {
        gyro->sum[i] = raw[i];
        gyro->minimum[i] = raw[i];
        gyro->maximum[i] = raw[i];
    }
}

static inline void update_bias(GyroCalibration *gyro)
{
    int16_t limit = 50;
    if (gyro->calibrating)
        limit = 512;
    int32_t bias[3];
    for (unsigned i = 0; i < 3; ++i) {
        int32_t average = (int32_t)((int64_t)gyro->sum[i] * 256 / gyro->count);
        int16_t rounded = gyro_round(average);
        uint16_t absolute = rounded < 0 ? -rounded : rounded;
        if (absolute >= limit)
            return;
        bias[i] = average;
    }

    for (unsigned i = 0; i < 3; ++i)
        gyro->bias_q8[i] = bias[i];
    gyro->complete = 1;
    if (gyro->adjustments < UINT16_MAX)
        ++gyro->adjustments;
    if (!gyro->reported) {
        gyro->changed = 1;
        gyro->reported = 1;
    }
}

static inline void track_bias(GyroCalibration *gyro, const int16_t *raw, uint16_t ms)
{
    if (gyro->calibrating && gyro->complete)
        return;
    int tolerance = gyro->calibrating ? 24 : 16;
    gyro->elapsed_ms += ms;
    if (gyro->elapsed_ms < SAMPLE_MS)
        return;
    uint16_t elapsed = gyro->elapsed_ms;
    gyro->elapsed_ms = 0;
    if (!gyro->count) {
        start_window(gyro, raw, elapsed);
        return;
    }
    for (unsigned i = 0; i < 3; ++i) {
        int low = raw[i] < gyro->minimum[i] ? raw[i] : gyro->minimum[i];
        int high = raw[i] > gyro->maximum[i] ? raw[i] : gyro->maximum[i];
        if (high - low > tolerance) {
            start_window(gyro, raw, elapsed);
            return;
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (raw[i] < gyro->minimum[i])
            gyro->minimum[i] = raw[i];
        if (raw[i] > gyro->maximum[i])
            gyro->maximum[i] = raw[i];
        gyro->sum[i] += raw[i];
    }
    ++gyro->count;
    gyro->stable_ms += elapsed;
    if (gyro->stable_ms < STABLE_MS)
        return;
    update_bias(gyro);
    gyro->stable_ms = 0;
    gyro->count = 0;
}

RAM_CODE void gyro_process(GyroCalibration *gyro, const int16_t *raw, const int16_t *accel,
                           int16_t *filtered, int16_t *out_accel, uint16_t ms)
{
    if (!gyro || !raw || !accel) {
        clear_axes(filtered);
        clear_axes(out_accel);
        return;
    }
    if (!gyro->ready) {
        clear_axes(filtered);
        clear_axes(out_accel);
        startup(gyro, raw, ms);
    } else {
        if (out_accel) {
            for (unsigned i = 0; i < 3; ++i)
                out_accel[i] = accel[i];
        }
        track_bias(gyro, raw, ms);
        if (filtered) {
            for (unsigned i = 0; i < 3; ++i)
                filtered[i] = clamp_axis(raw[i] - gyro_round(gyro->bias_q8[i]));
        }
    }
}
