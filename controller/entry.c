/* Controller startup and pairing mode. */
#include "boot.h"
#include "app.h"
#include "storage.h"
#include "sdk_version.h"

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
    link_status_reports = 6;
    gpio_set_func(GPIO_PB6, AS_GPIO);
    gpio_set_output_en(GPIO_PB6, 0);
    gpio_set_input_en(GPIO_PB6, 1);
    gpio_setup_up_down_resistor(GPIO_PB6, PM_PIN_PULLUP_10K);
    cpu_set_gpio_wakeup(GPIO_PB0, Level_High, 1);
    gpio_set_input_en(GPIO_PB0, 1);
    gpio_setup_up_down_resistor(GPIO_PB0, PM_PIN_PULLDOWN_100K);
}

int main(void)
{
    init_platform();
    app_config.initial[0] = 0;
    app_config.initial[2] = 3;
    app_config.initial[1] = 1;
    app_config.initial[9] = 0;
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
    wd_set_interval_ms(800, SYSTEM_CLOCK_HZ / 1000);
    wd_start();
    for (;;) {
        wd_clear();
        run_cycle();
    }
}

void begin_pairing(void)
{
    pairing_enabled = 1;
    analog_write(DEEP_ANA_REG2, 1);
}

void end_pairing(void)
{
    pairing_enabled = 0;
    analog_write(DEEP_ANA_REG2, 0);
}
