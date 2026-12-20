#include "system/boot.h"
#include "system/board.h"
#include "system/device.h"
#include "system/events.h"
#include "system/factory.h"
#include "system/power.h"
#include "system/power_modes.h"
#include "system/scheduler.h"
#include "system/sleep.h"
#include "system/state.h"
#include "system/timebase.h"
#include "driver/delay.h"
#include "haptics/engine.h"
#include "haptics/motor.h"
#include "input/calibration.h"
#include "input/inputs.h"
#include "input/shortcuts.h"
#include "lighting/display.h"
#include "lighting/indication.h"
#include "mapping/mapping.h"
#include "protocol/companion.h"
#include "protocol/controller.h"
#include "protocol/dock.h"
#include "protocol/transport.h"
#include "storage/sleep.h"

enum { CHECK_INPUT, CHECK_WAKE, READ_STATUS, ENTER_STATE, RUNNING };

enum {
    /* Time for the supplies and the ADC to settle after a cold start. */
    SETTLE_MS = 500,
    /* Pause between two looks at the startup indicator after a wake-up. */
    WAKE_RETRY_MS = 100,
    WAKE_RETRIES = 2,
    INDICATE_DELAY_MS = 500,
};

static uint8_t wake;
static uint8_t resume;
static uint8_t quick;
static uint8_t pending_resume;
static uint8_t attempts;
static uint8_t step;

void board_init(void)
{
    wake = consume_wake_flag();
    hardware_init();
    check_boot_reason(wake);
    resume = take_resume_flag();
    quick = take_quick_flag();
    timebase_init();
    adc_start();
    if (!quick)
        delay_ms(SETTLE_MS);
    watchdog_feed();
    scheduler_bind();
}

void devices_init(void)
{
    imu_init();
    controls_init();
    motor_init();
    reports_init();
    feedback_init();
}

void services_init(void)
{
    mapping_init();
    input_filters_init();
    calibration_init();
    shortcuts_init();
    protocol_init();
    companion_reports_init();
    device_init();
    haptics_init();
    test_init();
    indication_init();
    scheduler_init();
    power_init();
    sequence_init();
    watchdog_feed();
}

static int init_mode(RunState next)
{
    if (next == STATE_SLEEP) {
        pins_power_down();
    } else if (transition(STATE_NONE, next)) {
        set_state(next);
    } else {
        return 0;
    }
    return 1;
}

static void enter_state(void)
{
    status_refresh();
    const LinkState *link = link_state();
    uint8_t power =
        pending_resume || ((link->startup == 1 || !link->charging) && link->battery_low);
    if (power_state() == 2)
        power = 2;
    status_power(power);
    RunState next = requested_state();
    init_mode(next);
    if (next == STATE_READY)
        return;
    lights_update(0);
    if ((link_state()->charging || quick) && link_state()->transport != 2) {
        if (quick)
            indicate_now();
        else
            indicate_after(INDICATE_DELAY_MS);
    }
    record_event(6, 1, 0);
    record_event(8, 0, 0);
}

void boot_step(void)
{
    switch (step) {
        case CHECK_INPUT:
            if (quick) {
                step = CHECK_WAKE;
                break;
            }
            if (!startup_indicator() && (wake || resume) && attempts < WAKE_RETRIES) {
                ++attempts;
                delay_ms(WAKE_RETRY_MS);
                return;
            }
            step = CHECK_WAKE;
            break;
        case CHECK_WAKE:
            if (resume && !link_state()->battery_low && check_wake_input()) {
                set_resume_flag(0);
                resume = 0;
                pending_resume = 0;
                quick = 1;
            }
            resume_boot(wake);
            step = READ_STATUS;
            break;
        case READ_STATUS:
            status_refresh();
            step = ENTER_STATE;
            break;
        case ENTER_STATE:
            enter_state();
            step = RUNNING;
            break;
        default:
            break;
    }
}

void wait_for_startup(void)
{
    step = CHECK_INPUT;
    attempts = 0;
    pending_resume = resume;
    set_resume_flag(wake || resume);
    while (step != RUNNING) {
        watchdog_feed();
        boot_step();
    }
    watchdog_init();
    watchdog_feed();
}
