#include "control/mode_switch.h"
#include "base/clock.h"
#include "control/sleep.h"
#include "system/change_queue.h"
#include "system/reboot.h"
#include "driver/power_pins.h"
#include "display/display.h"
#include "display/indication.h"

enum {
    /* How long a mode change waits for the display to go dark. */
    DISPLAY_OFF_TIMEOUT_MS = 50,
    /* From cutting the board's power for a mode change to the restart. */
    MODE_SWITCH_REBOOT_MS = 600,
};

static struct {
    /* Set by the first notify_mode_change() and never cleared: the restart
     * ends it. */
    bool switching;
    /* The display has been told to go dark and has not answered yet. */
    bool waiting_display;
    /* When the wait for the display ends, in ticks(). */
    uint32_t deadline;
    /* What start_display() returned, for display_ready(). */
    uint32_t display_sequence;
} change;

void mode_switch_init(void)
{
    change.switching = false;
    change.waiting_display = false;
    change.deadline = 0;
    change.display_sequence = 0;
}

void notify_mode_change(ConnectionMode mode)
{
    if (change.switching)
        return;
    change.switching = true;
    change.waiting_display = true;
    change.deadline = ticks() + DISPLAY_OFF_TIMEOUT_MS;
    change.display_sequence = start_display(DISPLAY_OFF);
    request_mode_switch(mode);
    mute_output(true);
}

bool resume_pending(void)
{
    return change.switching;
}

bool mode_switch_poll(void)
{
    if (!change.waiting_display)
        return false;
    if (!display_ready(DISPLAY_OFF, change.display_sequence) &&
        (int32_t)(ticks() - change.deadline) < 0)
        return true;
    change.waiting_display = false;
    set_board_power(false);
    remember_resume();
    request_reboot_after(MODE_SWITCH_REBOOT_MS);
    return true;
}
