#include "driver/board.h"
#include "scheduler.h"
#include "power_modes.h"
#include "power.h"
#include "status.h"
#include "driver/pins.h"
#include "haptics/motor.h"
#include "haptics/pulse.h"
#include "protocol/output.h"
#include "protocol/transport.h"

static const uint8_t services[] = {
    [SERVICE_MAIN_UPDATE] = SEQUENCE_MAIN_UPDATE,
    [SERVICE_RADIO_UPDATE] = SEQUENCE_RADIO_UPDATE,
    [SERVICE_POWER_OFF] = SEQUENCE_OFF,
    [SERVICE_WAIT] = SEQUENCE_WAIT,
};

/* Passes the wake sequence waits before it starts. Kept from the factory
 * image, unused: nothing starts SEQUENCE_WAKE. */
enum { WAKE_DELAY_PASSES = 30 };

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
    set_sequence_mode(SEQUENCE_NONE);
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

void sequence_update(void)
{
    switch (sequence_stage()) {
        case SEQ_BEGIN: {
            uint8_t index = sequence_mode();
            const PowerMode *mode = power_mode(index);
            if (index == SEQUENCE_WAKE) {
                if (!notified) {
                    notified = 1;
                    wake_delay = 0;
                    break;
                }
                if (wake_delay < WAKE_DELAY_PASSES) {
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

int request_service(uint8_t service)
{
    if (service >= sizeof services)
        return 0;
    start_power_sequence(STAGE_SEQUENCE, services[service]);
    return 1;
}

uint8_t sequence_outputs(void)
{
    uint8_t mode = sequence_mode();
    switch (mode) {
        case SEQUENCE_WAKE:
            return sequence_stage() == SEQ_BEGIN ? SEQUENCE_RUNS : 0;
        case SEQUENCE_OFF:
            return SEQUENCE_RUNS | SEQUENCE_KEEPS_PROTOCOL;
        case SEQUENCE_RADIO_UPDATE:
            return SEQUENCE_RUNS | SEQUENCE_KEEPS_REPORTS;
        default:
            return SEQUENCE_RUNS;
    }
}

void begin_radio_update(void)
{
    set_pin_mode(0);
    route_wired();
    set_board_power(1);
    set_power_mode(0);
}

void begin_main_update(void)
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
