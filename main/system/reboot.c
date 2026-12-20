#include "system/reboot.h"
#include "base/clock.h"
#include "system/modes.h"
#include "system/mode_switch.h"
#include "system/power_state.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "driver/pins.h"
#include "driver/reset.h"
#include "haptics/notify.h"
#include "protocol/rumble.h"
#include "protocol/transport.h"

static struct {
    /* A restart is asked for. With delayed set it waits for the deadline;
     * after that it waits until no setting is left to write. */
    bool reboot, delayed;
    /* The restart sets the pins for pairing first. */
    bool pairing;
    uint32_t deadline;
    /* Command 0x1e: sleep once the replies have gone out. */
    bool power_off;
    /* The sleep setting changed: the idle timer starts again. */
    bool sleep_changed;
} requests;

void request_reboot(void)
{
    requests.reboot = true;
    requests.delayed = false;
    requests.pairing = false;
}

void request_reboot_after(uint32_t ms)
{
    requests.reboot = true;
    requests.delayed = ms != 0;
    requests.pairing = false;
    requests.deadline = ticks() + ms;
}

void request_pairing_reboot(uint32_t ms)
{
    requests.reboot = true;
    requests.delayed = ms != 0;
    requests.pairing = true;
    requests.deadline = ticks() + ms;
}

void restart_pairing(void)
{
    set_pin_mode(PIN_STATE_ACTIVE);
    request_reboot();
}

bool reboot_pending(void)
{
    return requests.reboot;
}

void request_power_off(void)
{
    requests.power_off = true;
}

void request_sleep_update(void)
{
    requests.sleep_changed = true;
}

void process_power_requests(void)
{
    if (requests.sleep_changed) {
        requests.sleep_changed = false;
        reset_inactivity();
    }
    if (requests.reboot) {
        if (requests.delayed) {
            if ((int32_t)(ticks() - requests.deadline) < 0)
                return;
            requests.delayed = false;
        }
        if (requests.pairing) {
            requests.pairing = false;
            set_pin_mode(PIN_STATE_ACTIVE);
        }
        if (!settings_busy()) {
            if (resume_pending())
                remember_resume();
            clear_output();
            request_pulse((Pulse){.type = PULSE_CANCEL});
            stop_effects();
            board_reset();
        }
    }
    if (requests.power_off && !send_depth(false)) {
        requests.power_off = false;
        begin_sleep(SLEEP_USER);
    }
}
