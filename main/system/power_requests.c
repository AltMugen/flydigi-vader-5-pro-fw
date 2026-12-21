#include "system/power_requests.h"
#include "driver/reset.h"
#include "protocol/transport.h"
#include "system/mode_switch.h"
#include "system/power_state.h"
#include "system/reboot.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "system/transitions.h"

void process_power_requests(void)
{
    if (take_sleep_update())
        reset_inactivity();
    if (reboot_pending()) {
        /* A restart with a delay holds the power-off back too. */
        if (reboot_delayed())
            return;
        if (!settings_busy()) {
            if (resume_pending())
                remember_resume();
            silence_outputs();
            stop_effects();
            board_reset();
        }
    }
    if (power_off_pending() && !send_depth(false)) {
        clear_power_off();
        begin_sleep(SLEEP_USER);
    }
}
