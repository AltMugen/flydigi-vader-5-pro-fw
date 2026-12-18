#include "test.h"
#include "engine.h"
#include "commands.h"

enum { OFF, MANUAL, SWEEP };
enum { TEST_LT = 16, TEST_RT, TEST_LEFT, TEST_RIGHT };

uint8_t test_state;
uint8_t sweep_channel;
uint32_t sweep_time;
uint16_t sweep_ms;
uint32_t sweep_phase;
uint16_t sweep_index;
uint8_t streaming;
uint16_t idle_ms;
uint16_t stream_ms;
uint32_t stream_phase;
uint8_t strength = 255;

static void test_channels(void)
{
    uint8_t triggers[4] = {0, 5, 64, 0};
    uint8_t grips[2] = {64, 0};
    set_effect(HAPTIC_BOTH, 3, triggers, sizeof triggers);
    set_effect(HAPTIC_GRIP | HAPTIC_BOTH, 2, grips, sizeof grips);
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
    test_stream_gains(lt * 64u / 255, rt * 64u / 255, left * 64u / 255, right * 64u / 255);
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
        test_stream_gains(64, 64, 64, 64);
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
