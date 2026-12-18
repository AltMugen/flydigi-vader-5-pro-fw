#include "system/sleep.h"
#include "sleep_policy.h"
#include "status.h"
#include "driver/delay.h"
#include "driver/pins.h"
#include "storage/sleep.h"

static uint8_t resume, quick;

void check_boot_reason(uint8_t wake)
{
    uint8_t state = 0;
    if (wake)
        return;
    uint8_t check = 0;
    if (!load_sleep_state(&state) || !state)
        return;

    /* Only interpret a saved state once its removal has been verified. */
    for (uint8_t tries = 0; tries < 3; ++tries) {
        clear_sleep_state();
        delay_ms(10);
        if (load_sleep_state(&check) && !check) {
            if (state == SAVED_RESUME)
                resume = 1;
            else if (state == SAVED_QUICK)
                quick = 1;
            else if (state == SAVED_IDLE || state == SAVED_UNPLUGGED) {
                save_sleep_state(SAVED_RESUME);
                enter_standby();
            }
            return;
        }
    }
}

uint8_t take_resume_flag(void)
{
    uint8_t flag = resume;
    resume = 0;
    return flag;
}

uint8_t take_quick_flag(void)
{
    uint8_t flag = quick;
    quick = 0;
    return flag;
}

void resume_boot(uint8_t wake)
{
    if (wake && standby_needed(SAVED_WAKE, link_state()->battery_low)) {
        save_sleep_state(SAVED_RESUME);
        enter_standby();
    }
}

void boot_poll(void)
{
}
