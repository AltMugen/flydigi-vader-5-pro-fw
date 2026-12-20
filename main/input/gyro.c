#include "input/gyro.h"
#include "base/axis_math.h"
#include "base/ram_code.h"
#include <string.h>

void gyro_reset(GyroCalibration *gyro)
{
    if (gyro)
        memset(gyro, 0, sizeof *gyro);
}

bool gyro_ready(const GyroCalibration *gyro)
{
    return gyro ? gyro->ready : false;
}

void gyro_offsets(const GyroCalibration *gyro, int16_t *bias, int16_t *accel)
{
    if (!gyro)
        return;
    for (unsigned i = 0; i < 3; ++i) {
        if (bias)
            bias[i] = gyro_round(gyro->bias_q8[i]);
        if (accel)
            accel[i] = 0;
    }
}

void gyro_load(GyroCalibration *gyro, const int16_t *bias, const int16_t *accel)
{
    if (!gyro || !bias)
        return;
    for (unsigned i = 0; i < 3; ++i)
        gyro->bias_q8[i] = bias[i] * GYRO_ONE;
    gyro->ready = true;
}

bool gyro_take_change(GyroCalibration *gyro)
{
    if (!gyro)
        return false;
    bool changed = gyro->changed;
    gyro->changed = false;
    return changed;
}

uint16_t gyro_adjustments(const GyroCalibration *gyro)
{
    return gyro ? gyro->adjustments : 0;
}

void gyro_begin(GyroCalibration *gyro)
{
    if (!gyro)
        return;
    gyro->calibrating = true;
    gyro->complete = false;
    gyro->count = 0;
    gyro->stable_ms = 0;
    gyro->elapsed_ms = 0;
}

void gyro_end(GyroCalibration *gyro)
{
    if (!gyro)
        return;
    gyro->calibrating = false;
    gyro->count = 0;
    gyro->stable_ms = 0;
    gyro->elapsed_ms = 0;
}

bool gyro_complete(const GyroCalibration *gyro)
{
    return gyro ? gyro->complete : false;
}

enum { SAMPLE_MS = 4, SKIP_SAMPLES = 50, STARTUP_SAMPLES = 50, STABLE_MS = 3000 };

/* Without a bias the gyro reports nothing: the first samples after power-on
 * go into an average that becomes the bias, unless a saved one was loaded
 * before that. With a bias the samples go out corrected, and the bias
 * follows the sensor whenever it lies still. The ready field holds which of
 * the two it is. */
typedef enum { GYRO_STARTUP, GYRO_TRACKING } GyroPhase;

static inline GyroPhase gyro_phase(const GyroCalibration *gyro)
{
    return gyro->ready ? GYRO_TRACKING : GYRO_STARTUP;
}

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
            gyro->bias_q8[i] =
                (int32_t)((int64_t)gyro->startup_sum[i] * GYRO_ONE / STARTUP_SAMPLES);
        gyro->ready = true;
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
        int32_t average = (int32_t)((int64_t)gyro->sum[i] * GYRO_ONE / gyro->count);
        int16_t rounded = gyro_round(average);
        uint16_t absolute = rounded < 0 ? -rounded : rounded;
        if (absolute >= limit)
            return;
        bias[i] = average;
    }

    for (unsigned i = 0; i < 3; ++i)
        gyro->bias_q8[i] = bias[i];
    gyro->complete = true;
    if (gyro->adjustments < UINT16_MAX)
        ++gyro->adjustments;
    if (!gyro->reported) {
        gyro->changed = true;
        gyro->reported = true;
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
    switch (gyro_phase(gyro)) {
        case GYRO_STARTUP:
            clear_axes(filtered);
            clear_axes(out_accel);
            startup(gyro, raw, ms);
            break;
        case GYRO_TRACKING:
            if (out_accel) {
                for (unsigned i = 0; i < 3; ++i)
                    out_accel[i] = accel[i];
            }
            track_bias(gyro, raw, ms);
            if (filtered) {
                for (unsigned i = 0; i < 3; ++i)
                    filtered[i] = clamp_axis(raw[i] - gyro_round(gyro->bias_q8[i]));
            }
            break;
    }
}
