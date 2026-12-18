#include "stream.h"
#include "driver/delay.h"

uint32_t last_packet;
uint8_t motor_active;
uint8_t lt_input, rt_input;
uint8_t lt_stream, rt_stream;
uint8_t lt_threshold = 6, rt_threshold = 6;
uint8_t lt_gain = 64, rt_gain = 64, left_gain = 64, right_gain = 64;
uint8_t last_lt = 128, last_rt = 128, last_left = 128, last_right = 128;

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
    return motor_active;
}

void stream_tick(void)
{
    if (motor_active && (uint32_t)(ticks() - last_packet) >= 50)
        motor_active = 0;
}
