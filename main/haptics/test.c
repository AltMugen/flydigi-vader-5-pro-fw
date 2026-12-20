#include "test.h"
#include "engine.h"
#include "channels.h"
#include "commands.h"
#include "haptics/units.h"

enum { OFF, MANUAL, SWEEP };
enum { TEST_LT = 16, TEST_RT, TEST_LEFT, TEST_RIGHT };
enum {
    SAMPLE_RATE = 2000,
    PERIOD_MS = 4,
    SAMPLES_PER_FRAME = SAMPLE_RATE * PERIOD_MS / 1000,
    PHASE_STEP = (UINT64_C(1) << 32) / SAMPLE_RATE,
    SWEEP_SAMPLES = SAMPLE_RATE * 5
};

enum { STREAM_TRIGGERS = 4, STREAM_GRIPS = 8 | 16, TRIGGER_PAIR = STREAM_TRIGGERS | HAPTIC_BOTH };

static const int8_t pulse_samples[64] = {
    0,    12,   25,   37,   49,   60,   71,  81,  90,  98,  106,  112,  117,  122,  125,  127,
    127,  125,  122,  117,  112,  106,  98,  90,  81,  71,  60,   49,   37,   25,   12,   0,
    0,    -12,  -25,  -37,  -49,  -60,  -71, -81, -90, -98, -106, -112, -117, -122, -125, -127,
    -127, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60,  -49,  -37,  -25,  -12,  0,
};

static uint8_t test_state;
static uint8_t sweep_channel;
static uint32_t sweep_time;
static uint16_t sweep_ms;
static uint32_t sweep_phase;
static uint16_t sweep_index;
static uint8_t streaming;
static uint16_t idle_ms;
static uint16_t stream_ms;
static uint32_t stream_phase;
static uint8_t strength = 255;

static void test_channels(void)
{
    uint8_t triggers[4] = {0, 5, 64, 0};
    uint8_t grips[2] = {64, 0};
    set_effect(HAPTIC_BOTH, TRIGGER_STREAM, triggers, sizeof triggers);
    set_effect(HAPTIC_GRIP | HAPTIC_BOTH, GRIP_STREAM, grips, sizeof grips);
}

static void stop_sweep(void)
{
    test_channels();
    test_grips(0, 0);
    stop_test_motors();
    streaming = 0;
    stream_ms = 0;
    sweep_channel = 0;
    sweep_time = 0;
    sweep_ms = 0;
    sweep_phase = 0;
    sweep_index = 0;
    if (test_state == SWEEP)
        test_state = MANUAL;
}

static void stop_stream(void)
{
    if (!has_grip_stream())
        test_grips(0, 0);
    stop_test_motors();
    streaming = 0;
    stream_ms = 0;
}

void set_test_motors(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt)
{
    uint8_t active = left | right | lt | rt;
    if (test_state == OFF)
        return;
    if (test_state == SWEEP)
        stop_sweep();
    idle_ms = 0;
    reset_stream_inputs();
    test_stream_gains(lt * GAIN_UNITY / 255, rt * GAIN_UNITY / 255, left * GAIN_UNITY / 255,
                      right * GAIN_UNITY / 255);
    if (!active) {
        stop_stream();
        return;
    }
    if (!has_grip_stream())
        test_grips(left, right);
    streaming = 1;
}

uint8_t motor_test_active(void)
{
    return test_state != OFF;
}

void motor_test_init(void)
{
    test_state = OFF;
    sweep_channel = 0;
    sweep_time = 0;
    sweep_ms = 0;
    sweep_phase = 0;
    sweep_index = 0;
    strength = 255;
    streaming = 0;
    idle_ms = 0;
    stream_ms = 0;
    stream_phase = 0;
}

/* Each frame interleaves the trigger signal with the two grip signals.
 * One turn of the phase accumulator covers all 64 samples. */
static void stream_frame(void)
{
    uint8_t data[1 + 3 * SAMPLES_PER_FRAME];
    uint8_t grips = has_grip_stream();
    data[0] = !grips ? TRIGGER_PAIR : TRIGGER_PAIR | STREAM_GRIPS;
    for (unsigned i = 0; i < SAMPLES_PER_FRAME; ++i) {
        uint8_t sample = SAMPLE_CENTER + pulse_samples[stream_phase >> 26] * 38 / 127;
        stream_phase += PHASE_STEP * 150;
        data[3 * i + 1] = sample;
        data[3 * i + 2] = grips ? sample : SAMPLE_CENTER;
        data[3 * i + 3] = grips ? sample : SAMPLE_CENTER;
    }
    timed_motor(data);
}

/* Ramp up for two seconds, hold for one, then ramp down for two. */
static void sweep_grips(void)
{
    unsigned level = strength;
    if (sweep_time < 2000)
        level = strength * sweep_time / 2000;
    else if (sweep_time >= 3000)
        level = strength - strength * (sweep_time - 3000) / 2000;
    test_grips(sweep_channel == TEST_LEFT ? level : 0, sweep_channel == TEST_RIGHT ? level : 0);
}

static void sweep_frame(void)
{
    if (sweep_channel == TEST_LEFT || sweep_channel == TEST_RIGHT) {
        sweep_grips();
    } else {
        /* Sweep the trigger from 60 to 150 Hz over the same five seconds. */
        uint8_t data[1 + 3 * SAMPLES_PER_FRAME];
        data[0] = sweep_channel == TEST_RT ? STREAM_TRIGGERS | HAPTIC_RIGHT
                                           : STREAM_TRIGGERS | HAPTIC_LEFT;
        for (uint8_t i = 0; i < SAMPLES_PER_FRAME; ++i) {
            uint8_t amplitude = strength * 38u / 255;
            int16_t sample =
                (int16_t)(SAMPLE_CENTER + pulse_samples[sweep_phase >> 26] * amplitude / 127);
            unsigned freq = 60 + 90 * sweep_index / SWEEP_SAMPLES;
            sweep_phase += PHASE_STEP * freq;
            data[3 * i + 1] = sample;
            data[3 * i + 2] = SAMPLE_CENTER;
            data[3 * i + 3] = SAMPLE_CENTER;
            if (sweep_index < SWEEP_SAMPLES)
                ++sweep_index;
        }
        timed_motor(data);
    }
}

void motor_test_update(uint16_t elapsed)
{
    if (streaming) {
        idle_ms += elapsed;
        if (idle_ms >= 150) {
            stop_stream();
        } else {
            stream_ms += elapsed;
            while (stream_ms >= PERIOD_MS) {
                stream_ms -= PERIOD_MS;
                stream_frame();
            }
        }
    }
    if (test_state != SWEEP)
        return;

    sweep_time += elapsed;
    sweep_ms += elapsed;
    while (sweep_ms >= PERIOD_MS) {
        sweep_ms -= PERIOD_MS;
        sweep_frame();
    }
    if (sweep_time >= 5000)
        stop_sweep();
}

void motor_test_command(uint8_t op, uint8_t value, uint8_t *status)
{
    switch (op) {
        case 0:
            if (test_state == OFF) {
                test_channels();
                test_state = MANUAL;
            }
            *status = 0;
            break;
        case 1:
            if (test_state == OFF) {
                *status = 1;
                break;
            }
            if (test_state == SWEEP)
                stop_sweep();
            test_channels();
            test_state = OFF;
            *status = 0;
            break;
        case 2:
            if (test_state == SWEEP)
                stop_sweep();
            *status = 0;
            break;
        case TEST_LT:
        case TEST_RT:
        case TEST_LEFT:
        case TEST_RIGHT:
            if (test_state == OFF) {
                *status = 1;
                break;
            }
            if (test_state == SWEEP)
                stop_sweep();
            reset_stream_inputs();
            test_stream_gains(GAIN_UNITY, GAIN_UNITY, GAIN_UNITY, GAIN_UNITY);
            strength = value;
            sweep_channel = op;
            sweep_time = 0;
            sweep_ms = 0;
            sweep_phase = 0;
            sweep_index = 0;
            test_state = SWEEP;
            *status = 0;
            break;
        default:
            *status = 255;
            return;
    }
}
