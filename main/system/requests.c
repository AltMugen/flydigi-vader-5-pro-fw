#include "protocol/output.h"
#include "power.h"
#include "system/sleep.h"
#include "sleep_policy.h"
#include "driver/board.h"
#include "settings.h"
#include "driver/delay.h"
#include "driver/pins.h"
#include "haptics/pulse.h"
#include "haptics/motor.h"
#include "protocol/transport.h"

static uint8_t reboot, shut_down, sleep_changed;
static uint8_t delayed, pairing;
static uint32_t deadline;

void request_reboot(void)
{
    reboot = 1;
    delayed = 0;
    pairing = 0;
}

void request_reboot_after(uint32_t ms)
{
    reboot = 1;
    delayed = ms != 0;
    pairing = 0;
    deadline = ticks() + ms;
}

void request_pairing_reboot(uint32_t ms)
{
    reboot = 1;
    delayed = ms != 0;
    pairing = 1;
    ms += ticks();
    deadline = ms;
}

/* Sets the pins for pairing at once and restarts on the next pass. */
void restart_pairing(void)
{
    set_pin_mode(PIN_STATE_ACTIVE);
    request_reboot();
}

uint8_t reboot_pending(void)
{
    return reboot;
}

void request_power_off(void)
{
    shut_down = 1;
}

void request_sleep_update(void)
{
    sleep_changed = 1;
}

void process_power_requests(void)
{
    if (sleep_changed) {
        sleep_changed = 0;
        reset_inactivity();
    }
    if (reboot) {
        if (delayed) {
            if ((int32_t)(ticks() - deadline) < 0)
                return;
            delayed = 0;
        }
        if (pairing) {
            pairing = 0;
            set_pin_mode(PIN_STATE_ACTIVE);
        }
        if (!settings_busy()) {
            if (resume_pending())
                remember_resume();
            clear_output();
            play_pulse((Pulse){.type = 1});
            stop_effects();
            board_reset();
        }
    }
    if (shut_down && !send_depth(0)) {
        shut_down = 0;
        begin_sleep(SLEEP_USER);
    }
}
