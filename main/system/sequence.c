#include "board.h"
#include "scheduler.h"
#include "power_modes.h"
#include "power.h"
#include "events.h"
#include "status.h"
#include "driver/pins.h"
#include "haptics/motor.h"
#include "haptics/pulse.h"
#include "protocol/output.h"
#include "protocol/transport.h"

static const uint8_t test_modes[] = {MODE_LOW_POWER, MODE_SUSPEND, MODE_OFF, MODE_RESERVED};

static uint8_t notified, wake_delay;

void sequence_init(void)
{
    sequence_stage_init();
    sequence_mode_init();
    reset_power_poll();
    notified = 0;
    wake_delay = 0;
}

void sequence_begin(uint8_t mode)
{
    set_sequence_mode(mode);
    reset_power_poll();
    notified = 0;
    wake_delay = 0;
    stop_effects();
    set_sequence_stage(SEQ_BEGIN);
}

void sequence_end(void)
{
    set_sequence_mode(MODE_NONE);
    notified = 0;
    wake_delay = 0;
    set_sequence_stage(SEQ_IDLE);
}

static inline void restart(void)
{
    set_startup_stage(STAGE_NORMAL);
    clear_output();
    play_pulse((Pulse){.type = 1});
    stop_effects();
    board_reset();
}

void sequence_update(Inputs *inputs)
{
    switch (sequence_stage()) {
        case SEQ_BEGIN: {
            uint8_t index = sequence_mode();
            const PowerMode *mode = power_mode(index);
            if (index == MODE_WAKE) {
                if (!notified) {
                    record_event(11, 0, 0);
                    notified = 1;
                    wake_delay = 0;
                    break;
                }
                if (wake_delay < 30) {
                    ++wake_delay;
                    break;
                }
            }
            if (mode) {
                if (mode->prepare)
                    mode->prepare();
                if (mode->enter)
                    mode->enter();
            }
            if (index != MODE_WAKE)
                record_event(11, 0, 0);
            set_sequence_stage(SEQ_WAIT);
            break;
        }
        case SEQ_WAIT:
            if (sequence_timed_out())
                restart();
            if (poll_sequence())
                set_sequence_stage(SEQ_COMPLETE);
            break;
        case SEQ_COMPLETE: {
            const PowerMode *mode = power_mode(sequence_mode());
            if (mode && mode->restart)
                restart();
            set_startup_stage(STAGE_NORMAL);
            break;
        }
        case SEQ_EXIT:
            set_startup_stage(STAGE_NORMAL);
            break;
        default:
            break;
    }
}

int request_test(uint8_t test)
{
    if (test >= sizeof test_modes)
        return 0;
    start_power_sequence(STAGE_SEQUENCE, test_modes[test]);
    return 1;
}

uint8_t sequence_outputs(void)
{
    uint8_t mode = sequence_mode();
    switch (mode) {
        case MODE_WAKE:
            return sequence_stage() == SEQ_BEGIN;
        case MODE_OFF:
            return 3;
        case MODE_SUSPEND:
            return 9;
        default:
            return 1;
    }
}

void enter_suspend(void)
{
    set_pin_mode(0);
    route_wired();
    set_board_power(1);
    set_power_mode(0);
}

void select_low_power(void)
{
    set_power_mode(1);
}

void select_wake(void)
{
    set_power_mode(1);
}

void select_off(void)
{
    set_power_mode(3);
}
