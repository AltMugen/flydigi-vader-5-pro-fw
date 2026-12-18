#include "power.h"
#include "board.h"
#include "driver/pins.h"

void request_reboot_after(uint32_t ms);
void request_pairing_reboot(uint32_t ms);

void enable_pairing_pin(void)
{
    set_pin_mode(2);
}

void restart_pairing(void)
{
    set_pin_mode(2);
    request_reboot();
}

void restart_pairing_after(uint32_t ms)
{
    request_pairing_reboot(ms);
}

void power_cut(void)
{
    board_power_off();
}

void reboot_after(uint32_t ms)
{
    request_reboot_after(ms);
}
