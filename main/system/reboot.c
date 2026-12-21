#include "system/reboot.h"
#include "base/clock.h"
#include "driver/pins.h"

/* No init clears these: a restart does. */
static struct {
    /* A restart is asked for. With delayed set it waits for the deadline;
     * after that it waits until no setting is left to write. */
    bool reboot, delayed;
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
}

void request_reboot_after(uint32_t ms)
{
    requests.reboot = true;
    requests.delayed = ms != 0;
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

bool reboot_delayed(void)
{
    if (requests.delayed && (int32_t)(ticks() - requests.deadline) >= 0)
        requests.delayed = false;
    return requests.delayed;
}

void request_power_off(void)
{
    requests.power_off = true;
}

bool power_off_pending(void)
{
    return requests.power_off;
}

void clear_power_off(void)
{
    requests.power_off = false;
}

void request_sleep_update(void)
{
    requests.sleep_changed = true;
}

bool take_sleep_update(void)
{
    bool changed = requests.sleep_changed;
    requests.sleep_changed = false;
    return changed;
}
