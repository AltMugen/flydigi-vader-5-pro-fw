/* Boot settings, device identity and pairing. */
#include "driver.h"
#include "app.h"
#include "storage.h"
#include "calibration.h"
#include "sdk_version.h"

#if PACKAGE_TYPE != FLASH_PACKAGE
#error "Select FLASH_PACKAGE in the B80 SDK calibration.h for the Vader 5 Pro"
#endif

const char version_strings[] _attribute_session_(".sdk_version") =
    SDK_VERSION(B80_S2_V1.5.0) "app_sdk_Mouse_V3.2.0$$$";

u32 link_tick;

int load_record(u32 base, void *dst, u8 size)
{
    u32 marker;
    int offset;
    for (offset = 0; offset < FLASH_SECTOR_SIZE - size; offset += size) {
        flash_read_page(base + offset, sizeof marker, (u8 *)&marker);
        if (marker == FLASH_ERASED_WORD)
            break;
    }
    offset -= size;
    if (offset >= 0) {
        flash_read_page(base + offset, size, dst);
        if (offset > RECORD_COMPACT_AFTER) {
            flash_erase_sector(base);
            sleep_us(10);
            flash_write_page(base, size, dst);
            offset = 0;
        }
    }
    return offset;
}

void fill_random(int n, u8 *dst)
{
    int i = 0;
    u32 value = 0;
    for (; i < n; i++) {
        if (!(i & 3))
            value = rand();
        dst[i] = value;
        value >>= 8;
    }
}

void load_settings(void)
{
    flash_read_page(SETTINGS_BASE, sizeof tx_settings, tx_settings.bytes);
    if (tx_settings.id == FLASH_ERASED_WORD) {
        fill_random(sizeof tx_settings.id, tx_settings.bytes);
        flash_write_page(SETTINGS_BASE, sizeof tx_settings.id, tx_settings.bytes);
    }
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
    blc_pm_select_internal_32k_crystal();
    cpu_wakeup_init(EXTERNAL_XTAL_24M);
    wd_32k_stop();
    user_read_flash_value_calib();
    clock_init(SYS_CLK_48M_Crystal);
    gpio_init(1);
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
    flash_peer_offset = load_record(RECEIVER_RECORD_BASE, &unit_id, sizeof unit_id);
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

u32 crc16(const u8 *p, int n)
{
    u16 taps[2] = {0, 0xa001};
    u32 result = 0xffff;
    for (int i = n; i > 0; --i) {
        u32 byte = *p++;
        for (int j = 0; j < 8; j++) {
            result = (result >> 1) ^ taps[(result ^ byte) & 1];
            byte >>= 1;
        }
    }
    return result;
}
