#include "power_modes.h"
#include <stddef.h>

const PowerMode power_modes[6] = {
    {0},
    {0},
    {NULL, enter_suspend, suspend_poll, 1},
    {NULL, select_low_power, NULL, 0},
    {NULL, select_wake, wake_poll, 1},
    {enter_shutdown, select_off, shutdown_poll, 1},
};

static uint8_t mode, stage;

void sequence_stage_init(void)
{
    stage = SEQ_IDLE;
}

uint8_t sequence_stage(void)
{
    return stage;
}

void set_sequence_stage(uint8_t next)
{
    if (stage != next)
        stage = next;
}

void sequence_mode_init(void)
{
    mode = MODE_NONE;
}

uint8_t sequence_mode(void)
{
    return mode;
}

void set_sequence_mode(uint8_t next)
{
    if (next <= MODE_OFF)
        mode = next;
}

const PowerMode *power_mode(uint8_t index)
{
    return index <= MODE_OFF ? &power_modes[index] : NULL;
}
