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

/* What each service sequence does: prepare and enter run once, poll is asked
 * until it says the sequence is done, and restart tells whether the controller
 * restarts then. A sequence without poll ends only by the timeout. */
const PowerMode power_modes[SEQUENCE_OFF + 1] = {
    [SEQUENCE_NONE] = {0},
    [SEQUENCE_WAIT] = {0},
    [SEQUENCE_RADIO_UPDATE] = {.enter = begin_radio_update,
                               .poll = radio_update_poll,
                               .restart = 1},
    [SEQUENCE_MAIN_UPDATE] = {.enter = begin_main_update},
    /* Kept from the factory image, unused: nothing starts SEQUENCE_WAKE. */
    [SEQUENCE_WAKE] = {.enter = select_wake, .poll = wake_poll, .restart = 1},
    [SEQUENCE_OFF] = {.prepare = enter_shutdown,
                      .enter = select_off,
                      .poll = shutdown_poll,
                      .restart = 1},
};

/* What the display board is given to wake before it is talked to. */
enum { DISPLAY_WAKE_DELAY_MS = 20 };

static uint8_t mode, stage;

void stop_effects(void)
{
    silence_grips();
    board_wake();
    delay_ms(DISPLAY_WAKE_DELAY_MS);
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

void stop_controller(uint8_t power)
{
    if (power != DEVICE_STANDBY)
        return;
    clear_output();
    play_pulse((Pulse){.type = 1});
    stop_effects();
    pins_power_down();
}
