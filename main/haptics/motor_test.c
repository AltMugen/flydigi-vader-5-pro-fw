#include "haptics/motor_test.h"
#include "haptics/channels.h"
#include "haptics/commands.h"
#include "haptics/motor_stream.h"
#include "haptics/units.h"
#include "base/motors.h"

typedef enum { OFF, MANUAL, SWEEP } TestState;
enum {
    SAMPLE_RATE = 2000,
    PERIOD_MS = STREAM_GROUPS * 1000 / SAMPLE_RATE, /* what one stream packet plays for */
    PHASE_STEP = (UINT64_C(1) << 32) / SAMPLE_RATE,
    SWEEP_SAMPLES = SAMPLE_RATE * 5
};

static const int8_t pulse_samples[64] = {
    0,    12,   25,   37,   49,   60,   71,  81,  90,  98,  106,  112,  117,  122,  125,  127,
    127,  125,  122,  117,  112,  106,  98,  90,  81,  71,  60,   49,   37,   25,   12,   0,
    0,    -12,  -25,  -37,  -49,  -60,  -71, -81, -90, -98, -106, -112, -117, -122, -125, -127,
    -127, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60,  -49,  -37,  -25,  -12,  0,
};

static struct {
    TestState state;
    uint8_t strength; /* peak level of a sweep, out of 255 */

    /* A sweep of one motor, started by a command. */
    uint8_t sweep_channel; /* a MotorTestOp from MOTOR_TEST_LT, 0 when none is chosen */
    uint32_t sweep_time;   /* ms since the sweep began */
    uint16_t sweep_ms;     /* ms not yet turned into frames */
    uint32_t sweep_phase;  /* phase accumulator of the trigger signal */
    uint16_t sweep_index;  /* trigger samples sent so far */

    /* The steady signal that motor_test_drive() asks for. */
    bool streaming;
    uint16_t idle_ms;      /* ms since motor_test_drive() last asked */
    uint16_t stream_ms;    /* ms not yet turned into frames */
    uint32_t stream_phase; /* phase accumulator */
} test = {.strength = 255};

static void test_channels(void)
{
    uint8_t triggers[4] = {0, 5, 64, 0};
    uint8_t grips[2] = {64, 0};
    set_channel_mode(HAPTIC_BOTH, TRIGGER_STREAM, triggers, sizeof triggers);
    set_channel_mode(HAPTIC_GRIP | HAPTIC_BOTH, GRIP_STREAM, grips, sizeof grips);
}

/* Drives the grips straight, past grips.c, unless they take their samples from
 * the stream like the triggers. */
static void test_grips(uint8_t left, uint8_t right)
{
    if (!has_grip_stream())
        drive_grips(left, right);
}

/* A trigger at rest is not to silence the test's samples. */
static void reset_stream_inputs(void)
{
    motor_stream_set_thresholds(0, 0);
    motor_stream_set_inputs(0, 0);
}

/* Puts the sweep back at its start, with no channel chosen. */
static void reset_sweep(void)
{
    test.sweep_channel = 0;
    test.sweep_time = 0;
    test.sweep_ms = 0;
    test.sweep_phase = 0;
    test.sweep_index = 0;
}

static void stop_sweep(void)
{
    test_channels();
    test_grips(0, 0);
    stop_motors();
    test.streaming = false;
    test.stream_ms = 0;
    reset_sweep();
    if (test.state == SWEEP)
        test.state = MANUAL;
}

static void stop_stream(void)
{
    test_grips(0, 0);
    stop_motors();
    test.streaming = false;
    test.stream_ms = 0;
}

void motor_test_drive(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt)
{
    uint8_t active = left | right | lt | rt;
    if (test.state == OFF)
        return;
    if (test.state == SWEEP)
        stop_sweep();
    test.idle_ms = 0;
    reset_stream_inputs();
    motor_stream_set_gains(lt * GAIN_UNITY / 255, rt * GAIN_UNITY / 255, left * GAIN_UNITY / 255,
                           right * GAIN_UNITY / 255);
    if (!active) {
        stop_stream();
        return;
    }
    test_grips(left, right);
    test.streaming = true;
}

bool motor_test_active(void)
{
    return test.state != OFF;
}

void motor_test_init(void)
{
    test.state = OFF;
    reset_sweep();
    test.strength = 255;
    test.streaming = false;
    test.idle_ms = 0;
    test.stream_ms = 0;
    test.stream_phase = 0;
}

/* Each frame interleaves the trigger signal with the two grip signals.
 * One turn of the phase accumulator covers all 64 samples. */
static void stream_frame(void)
{
    bool grips = has_grip_stream();
    StreamPacket packet;
    packet.flags = STREAM_TRIGGERS | STREAM_BOTH | (grips ? STREAM_GRIPS : 0);
    for (unsigned i = 0; i < STREAM_GROUPS; ++i) {
        uint8_t sample = SAMPLE_CENTER + pulse_samples[test.stream_phase >> 26] * 38 / 127;
        test.stream_phase += PHASE_STEP * 150;
        uint8_t grip = grips ? sample : SAMPLE_CENTER;
        packet.groups[i] = (StreamGroup){.trigger = sample, .grips = {grip, grip}};
    }
    timed_motor((const uint8_t *)&packet);
}

/* Ramp up for two seconds, hold for one, then ramp down for two. */
static void sweep_grips(void)
{
    unsigned level = test.strength;
    if (test.sweep_time < 2000)
        level = test.strength * test.sweep_time / 2000;
    else if (test.sweep_time >= 3000)
        level = test.strength - test.strength * (test.sweep_time - 3000) / 2000;
    test_grips(test.sweep_channel == MOTOR_TEST_LEFT ? level : 0,
               test.sweep_channel == MOTOR_TEST_RIGHT ? level : 0);
}

/* Sweep the trigger from 60 to 150 Hz over the same five seconds. */
static void sweep_trigger(void)
{
    uint8_t amplitude = test.strength * 38u / 255;
    StreamPacket packet;
    packet.flags =
        STREAM_TRIGGERS | (test.sweep_channel == MOTOR_TEST_RT ? STREAM_RIGHT : STREAM_LEFT);
    for (unsigned i = 0; i < STREAM_GROUPS; ++i) {
        uint8_t sample = SAMPLE_CENTER + pulse_samples[test.sweep_phase >> 26] * amplitude / 127;
        unsigned freq = 60 + 90 * test.sweep_index / SWEEP_SAMPLES;
        test.sweep_phase += PHASE_STEP * freq;
        packet.groups[i] =
            (StreamGroup){.trigger = sample, .grips = {SAMPLE_CENTER, SAMPLE_CENTER}};
        if (test.sweep_index < SWEEP_SAMPLES)
            ++test.sweep_index;
    }
    timed_motor((const uint8_t *)&packet);
}

static void sweep_frame(void)
{
    if (test.sweep_channel == MOTOR_TEST_LEFT || test.sweep_channel == MOTOR_TEST_RIGHT)
        sweep_grips();
    else
        sweep_trigger();
}

void motor_test_update(uint16_t elapsed)
{
    if (test.streaming) {
        test.idle_ms += elapsed;
        if (test.idle_ms >= 150) {
            stop_stream();
        } else {
            test.stream_ms += elapsed;
            while (test.stream_ms >= PERIOD_MS) {
                test.stream_ms -= PERIOD_MS;
                stream_frame();
            }
        }
    }
    if (test.state != SWEEP)
        return;

    test.sweep_time += elapsed;
    test.sweep_ms += elapsed;
    while (test.sweep_ms >= PERIOD_MS) {
        test.sweep_ms -= PERIOD_MS;
        sweep_frame();
    }
    if (test.sweep_time >= 5000)
        stop_sweep();
}

static MotorTestStatus start_sweep(MotorTestOp motor, uint8_t strength)
{
    if (test.state == OFF)
        return MOTOR_TEST_NOT_RUNNING;
    if (test.state == SWEEP)
        stop_sweep();
    reset_stream_inputs();
    motor_stream_set_gains(GAIN_UNITY, GAIN_UNITY, GAIN_UNITY, GAIN_UNITY);
    test.strength = strength;
    reset_sweep();
    test.sweep_channel = motor;
    test.state = SWEEP;
    return MOTOR_TEST_OK;
}

MotorTestStatus motor_test_command(MotorTestOp op, uint8_t value)
{
    switch (op) {
        case MOTOR_TEST_BEGIN:
            if (test.state == OFF) {
                test_channels();
                test.state = MANUAL;
            }
            return MOTOR_TEST_OK;
        case MOTOR_TEST_END:
            if (test.state == OFF)
                return MOTOR_TEST_NOT_RUNNING;
            if (test.state == SWEEP)
                stop_sweep();
            test_channels();
            test.state = OFF;
            return MOTOR_TEST_OK;
        case MOTOR_TEST_STOP_SWEEP:
            if (test.state == SWEEP)
                stop_sweep();
            return MOTOR_TEST_OK;
        case MOTOR_TEST_LT:
        case MOTOR_TEST_RT:
        case MOTOR_TEST_LEFT:
        case MOTOR_TEST_RIGHT:
            return start_sweep(op, value);
        default:
            return MOTOR_TEST_UNKNOWN;
    }
}
