#include "control/boot.h"
#include "base/clock.h"
#include "control/factory_test.h"
#include "control/power_state.h"
#include "control/scheduler.h"
#include "control/service_sequence.h"
#include "control/sleep.h"
#include "control/state.h"
#include "control/transitions.h"
#include "system/device.h"
#include "system/status.h"
#include "driver/adc.h"
#include "driver/clock_setup.h"
#include "driver/delay.h"
#include "driver/hardware.h"
#include "driver/irq.h"
#include "driver/mh2113_unlock.h"
#include "driver/pins.h"
#include "driver/power_pins.h"
#include "driver/pwm.h"
#include "driver/spi.h"
#include "driver/timebase.h"
#include "haptics/grips.h"
#include "haptics/haptics.h"
#include "input/calibration.h"
#include "input/activity.h"
#include "input/motion.h"
#include "input/process.h"
#include "input/sample.h"
#include "input/shortcuts.h"
#include "display/link.h"
#include "display/indication.h"
#include "mapping/mapping.h"
#include "protocol/board_port.h"
#include "protocol/dock.h"
#include "protocol/protocol.h"
#include "protocol/transport.h"
#include "storage/records.h"
#include "storage/sleep.h"
#include "usb/device.h"

enum {
    /* Time for the supplies and the ADC to settle after a cold start. */
    SETTLE_MS = 500,
    /* Pause between two looks at the startup indicator after a wake-up. */
    WAKE_RETRY_MS = 100,
    WAKE_RETRIES = 2,
    INDICATE_DELAY_MS = 500,
};

static BootState boot;

/* check_boot_reason() looks at the saved sleep state only when the wake flag
 * was not set, and finds at most one of resume and quick there, so no two of
 * the three are ever set together. */
static BootReason boot_reason(bool wake, bool resume, bool quick)
{
    if (wake)
        return BOOT_WAKE;
    if (resume)
        return BOOT_RESUME;
    return quick ? BOOT_QUICK : BOOT_COLD;
}

/* Brings the processor and the board up from reset. The order is the factory
 * image's, and some of it matters: irq_init() sets the priority grouping
 * once, before any interrupt gets a priority, and nothing changes it later
 * (see driver/irq.h); the clocks come before everything that derives a rate
 * from them; and pins_init() powers the display board before anything talks
 * to it. */
static void init_hardware(void)
{
    irq_init();
    configure_clocks();
    serial_init();
    usb_hardware_init();
    pins_init();
    delay_init();
    storage_init();
    pwm_init();
    spi_init();
    wake_pin_init();
    adc_configure();
    aux_clock(ENABLE);
    aux_disable();
}

void board_init(void)
{
    bool wake = consume_wake_flag();
    init_hardware();
    check_boot_reason(wake);
    bool resume = take_resume_flag();
    bool quick = take_quick_flag();
    boot.reason = boot_reason(wake, resume, quick);
    timebase_init();
    adc_start();
    if (boot.reason != BOOT_QUICK)
        delay_ms(SETTLE_MS);
    watchdog_feed();
    scheduler_bind();
}

void devices_init(void)
{
    imu_init();
    controls_init();
    grips_init();
    transport_init();
    dock_init();
}

void services_init(void)
{
    mapping_init();
    input_filters_init();
    calibration_init();
    activity_init();
    shortcuts_init();
    protocol_init();
    device_init();
    haptics_init();
    factory_init();
    indication_init();
    power_init();
    sequence_init();
    watchdog_feed();
}

/* Enters the first state. Sleep has no transition: the pins go down and the
 * state stays as it is. */
static void enter_first(RunState next)
{
    if (next == STATE_SLEEP)
        pins_power_down();
    else if (transition(STATE_NONE, next))
        set_state(next);
}

static void enter_state(void)
{
    status_refresh();
    const DeviceStatus *link = device_status();
    bool standby = boot.pending_resume || ((link->resume || !link->active) && link->charging);
    PowerState power = standby ? DEVICE_STANDBY : DEVICE_ON;
    if (power_state() == DEVICE_RESUMING)
        power = DEVICE_RESUMING;
    status_power(power);
    RunState next = requested_state();
    enter_first(next);
    if (next == STATE_READY)
        return;
    display_poll(0);
    bool quick = boot.reason == BOOT_QUICK;
    if ((device_status()->active || quick) && device_status()->transport != TRANSPORT_INJECTED) {
        if (quick)
            indicate_now();
        else
            indicate_after(INDICATE_DELAY_MS);
    }
}

void boot_step(void)
{
    switch (boot.step) {
        case BOOT_STEP_INPUT: {
            if (boot.reason == BOOT_QUICK) {
                boot.step = BOOT_STEP_WAKE;
                break;
            }
            bool woken = boot.reason == BOOT_WAKE || boot.reason == BOOT_RESUME;
            if (!startup_indicator() && woken && boot.attempts < WAKE_RETRIES) {
                ++boot.attempts;
                delay_ms(WAKE_RETRY_MS);
                return;
            }
            boot.step = BOOT_STEP_WAKE;
            break;
        }
        case BOOT_STEP_WAKE:
            /* A press during the resume means the user wants the controller
             * on: the resume is off and the start is a quick one. */
            if (boot.reason == BOOT_RESUME && !device_status()->charging && check_wake_input()) {
                status_resume(false);
                boot.pending_resume = false;
                boot.reason = BOOT_QUICK;
            }
            resume_boot(boot.reason == BOOT_WAKE);
            boot.step = BOOT_STEP_STATUS;
            break;
        case BOOT_STEP_STATUS:
            status_refresh();
            boot.step = BOOT_STEP_ENTER;
            break;
        case BOOT_STEP_ENTER:
            enter_state();
            boot.step = BOOT_STEP_DONE;
            break;
        default:
            break;
    }
}

void wait_for_startup(void)
{
    boot.step = BOOT_STEP_INPUT;
    boot.attempts = 0;
    boot.pending_resume = boot.reason == BOOT_RESUME;
    status_resume(boot.reason == BOOT_WAKE || boot.reason == BOOT_RESUME);
    while (boot.step != BOOT_STEP_DONE) {
        watchdog_feed();
        boot_step();
    }
    watchdog_init();
    watchdog_feed();
}
