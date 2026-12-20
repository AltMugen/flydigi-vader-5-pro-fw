#include "power_modes.h"
#include "power.h"
#include "status.h"
#include "driver/pins.h"
#include "driver/board.h"
#include "driver/delay.h"
#include "haptics/motor.h"
#include "haptics/pulse.h"
#include "protocol/output.h"
#include <stddef.h>

const PowerMode power_modes[6] = {
    {0},
    {0},
    {NULL, begin_radio_update, radio_update_poll, 1},
    {NULL, begin_main_update, NULL, 0},
    {NULL, select_wake, wake_poll, 1},
    {enter_shutdown, select_off, shutdown_poll, 1},
};

static uint8_t mode, stage;

void stop_effects(void)
{
    silence_grips();
    board_wake();
    delay_ms(20);
}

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
    mode = SEQUENCE_NONE;
}

uint8_t sequence_mode(void)
{
    return mode;
}

void set_sequence_mode(uint8_t next)
{
    if (next <= SEQUENCE_OFF)
        mode = next;
}

const PowerMode *power_mode(uint8_t index)
{
    return index <= SEQUENCE_OFF ? &power_modes[index] : NULL;
}

void stop_controller(uint8_t low)
{
    if (low != 1)
        return;
    clear_output();
    play_pulse((Pulse){.type = 1});
    stop_effects();
    pins_power_down();
}
