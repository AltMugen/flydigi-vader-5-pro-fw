/* Controller startup and pairing mode. */
#include "boot.h"
#include "link.h"
#include "radio.h"
#include "cycle.h"
#include "host.h"
#include "main_mcu.h"
#include "usb_device.h"
#include "update.h"
#include "storage.h"
#include "pins.h"

enum { STARTUP_STATUS_REPORTS = 6, WATCHDOG_MS = 800 };

const char version_strings[] _attribute_session_(".sdk_version") =
    SDK_VERSION(B80_S2_V1.6.0) "app_sdk_Mouse_V3.2.0$$$";

static void init_io(void)
{
    radio_init();
    init_link();
    timer0_set_mode(TIMER_MODE_SYSCLK, 0, SYSTEM_CLOCK_HZ / 1000);
    timer_start(TIMER0);
    setup_usb();
    configure_uart();
    pm_set_suspend_power_cfg(PM_POWER_USB, 1);
    irq_enable();
    startup_pending = 1;
    system_notify_time = clock_time();
    link_status_reports = STARTUP_STATUS_REPORTS;
    gpio_set_func(RADIO_SELECT_PIN, AS_GPIO);
    gpio_set_output_en(RADIO_SELECT_PIN, 0);
    gpio_set_input_en(RADIO_SELECT_PIN, 1);
    gpio_setup_up_down_resistor(RADIO_SELECT_PIN, PM_PIN_PULLUP_10K);
    cpu_set_gpio_wakeup(WAKE_PIN, Level_High, 1);
    gpio_set_input_en(WAKE_PIN, 1);
    gpio_setup_up_down_resistor(WAKE_PIN, PM_PIN_PULLDOWN_100K);
}

int main(void)
{
    init_platform();
    app_config.mode = MODE_RADIO;
    app_config.forget_peer = 0;
    app_config.output_repeats = 0;
    app_config.channel_stats = 0;
    app_config.packet_counts = COUNTS_OFF;
    random_generator_init();
    read_image_crc();
    load_settings();
    flash_peer_offset =
        load_record(RECEIVER_RECORD_BASE, &paired_receiver_id, sizeof paired_receiver_id);
    init_io();
    reset_queues();
    wd_set_interval_ms(WATCHDOG_MS, SYSTEM_CLOCK_HZ / 1000);
    wd_start();
    for (;;) {
        wd_clear();
        run_cycle();
    }
}
