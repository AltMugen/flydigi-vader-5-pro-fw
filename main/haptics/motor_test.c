#include "haptics/motor_test.h"
#include "haptics/channels.h"
#include "haptics/commands.h"
#include "haptics/motor_stream.h"
#include "haptics/units.h"
#include "base/motors.h"

enum {
    SAMPLE_RATE = 2000,
    PERIOD_MS = STREAM_GROUPS * 1000 / SAMPLE_RATE, /* what one stream packet plays for */
    PHASE_STEP = (UINT64_C(1) << 32) / SAMPLE_RATE
};

static const int8_t pulse_samples[64] = {
    0,    12,   25,   37,   49,   60,   71,  81,  90,  98,  106,  112,  117,  122,  125,  127,
    127,  125,  122,  117,  112,  106,  98,  90,  81,  71,  60,   49,   37,   25,   12,   0,
    0,    -12,  -25,  -37,  -49,  -60,  -71, -81, -90, -98, -106, -112, -117, -122, -125, -127,
    -127, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60,  -49,  -37,  -25,  -12,  0,
};

static struct {
    bool running; /* between MOTOR_TEST_BEGIN and MOTOR_TEST_END */

    /* The steady signal that motor_test_drive() asks for. */
    bool streaming;
    uint16_t idle_ms;      /* ms since motor_test_drive() last asked */
    uint16_t stream_ms;    /* ms not yet turned into frames */
    uint32_t stream_phase; /* phase accumulator */
} test;

static void test_channels(void)
{
    uint8_t triggers[4] = {0, 5, 64, 0};
    set_channel_mode(HAPTIC_BOTH, TRIGGER_STREAM, triggers, sizeof triggers);
}

/* A trigger at rest is not to silence the test's samples. */
static void reset_stream_inputs(void)
{
    motor_stream_set_thresholds(0, 0);
    motor_stream_set_inputs(0, 0);
}

static void stop_stream(void)
{
    drive_grips(0, 0);
    stop_motors();
    test.streaming = false;
    test.stream_ms = 0;
}

void motor_test_drive(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt)
{
    uint8_t active = left | right | lt | rt;
    if (!test.running)
        return;
    test.idle_ms = 0;
    reset_stream_inputs();
    motor_stream_set_gains(lt * GAIN_UNITY / 255, rt * GAIN_UNITY / 255, left * GAIN_UNITY / 255,
                           right * GAIN_UNITY / 255);
    if (!active) {
        stop_stream();
        return;
    }
    drive_grips(left, right);
    test.streaming = true;
}

bool motor_test_active(void)
{
    return test.running;
}

void motor_test_init(void)
{
    test.running = false;
    test.streaming = false;
    test.idle_ms = 0;
    test.stream_ms = 0;
    test.stream_phase = 0;
}

/* A frame of the trigger signal for both triggers. The grips are driven
 * straight, so their samples stay at the centre. One turn of the phase
 * accumulator covers all 64 samples. */
static void stream_frame(void)
{
    StreamPacket packet;
    packet.flags = STREAM_TRIGGERS | STREAM_BOTH;
    for (unsigned i = 0; i < STREAM_GROUPS; ++i) {
        uint8_t sample = SAMPLE_CENTER + pulse_samples[test.stream_phase >> 26] * 38 / 127;
        test.stream_phase += PHASE_STEP * 150;
        packet.groups[i] =
            (StreamGroup){.trigger = sample, .grips = {SAMPLE_CENTER, SAMPLE_CENTER}};
    }
    timed_motor((const uint8_t *)&packet);
}

void motor_test_update(uint16_t elapsed)
{
    if (!test.streaming)
        return;
    test.idle_ms += elapsed;
    if (test.idle_ms >= 150) {
        stop_stream();
        return;
    }
    test.stream_ms += elapsed;
    while (test.stream_ms >= PERIOD_MS) {
        test.stream_ms -= PERIOD_MS;
        stream_frame();
    }
}

MotorTestStatus motor_test_command(MotorTestOp op, uint8_t value)
{
    (void)value;
    switch (op) {
        case MOTOR_TEST_BEGIN:
            if (!test.running) {
                test_channels();
                test.running = true;
            }
            return MOTOR_TEST_OK;
        case MOTOR_TEST_END:
            if (!test.running)
                return MOTOR_TEST_NOT_RUNNING;
            test_channels();
            test.running = false;
            return MOTOR_TEST_OK;
        default:
            return MOTOR_TEST_UNKNOWN;
    }
}
