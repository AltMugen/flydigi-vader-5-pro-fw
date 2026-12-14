/* Boot settings, device identity and pairing. */
#include "boot.h"
#include "app.h"
#include "storage.h"
#include "sdk_version.h"

const char version_strings[] _attribute_session_(".sdk_version") =
    SDK_VERSION(B80_S2_V1.5.0) "app_sdk_Mouse_V3.2.0$$$";

u32 link_tick;
u8 radio_link_option = DEFAULT_LINK_OPTION;

LinkFrame pairing_template = {.dma_length = 14, .radio_length = 13};

void load_settings(void)
{
    u8 *record = (u8 *)&tx_settings;
    flash_read_page(SETTINGS_BASE, sizeof tx_settings, record);
    if (tx_settings.id == FLASH_ERASED_WORD)
        generate_device_id(record);
    if (tx_settings.pair_power == FLASH_ERASED_BYTE)
        tx_settings.pair_power = RF_POWER_P3p95dBm;
    if (tx_settings.tx_power == FLASH_ERASED_BYTE)
        tx_settings.tx_power = RF_POWER_P8p99dBm;
    /* 0xa8 matches a B80 power code, but this build never passes byte 11 to the radio. */
    if (tx_settings.option_11 == FLASH_ERASED_BYTE)
        tx_settings.option_11 = 0xa8;
    if (tx_settings.link_option == FLASH_ERASED_BYTE)
        radio_link_option = DEFAULT_LINK_OPTION;
    else
        radio_link_option = tx_settings.link_option;
    if (tx_settings.xtal_cap != FLASH_ERASED_BYTE)
        rf_update_internal_cap(tx_settings.xtal_cap);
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
