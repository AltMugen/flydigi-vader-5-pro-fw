/* Boot settings, device identity and pairing. */
#include "driver.h"
#include "app.h"
#include "b80_registers.h"
#include "storage.h"

u32 link_tick;

static u16 watchdog_period;

int load_record(u32 base, void *dst, u8 size)
{
    u32 marker;
    int offset;
    for (offset = 0; offset < FLASH_SECTOR_SIZE - size; offset += size) {
        flash_read_page(base + offset, 4, (u8 *)&marker);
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
        fill_random(4, tx_settings.bytes);
        flash_write_page(SETTINGS_BASE, 4, tx_settings.bytes);
    }
    if (tx_settings.bytes[SETTING_PAIR_POWER] == FLASH_ERASED_BYTE)
        tx_settings.bytes[SETTING_PAIR_POWER] = 191;
    if (tx_settings.bytes[SETTING_TX_POWER] == FLASH_ERASED_BYTE)
        tx_settings.bytes[SETTING_TX_POWER] = 43;
    if (tx_settings.bytes[11] == FLASH_ERASED_BYTE)
        tx_settings.bytes[11] = 168;
    if (tx_settings.bytes[15] == FLASH_ERASED_BYTE)
        ((u8 *)defaults)[8] = 8;
    else
        ((u8 *)defaults)[8] = tx_settings.bytes[15];
    if (tx_settings.bytes[SETTING_CAP] != FLASH_ERASED_BYTE)
        rf_update_internal_cap(tx_settings.bytes[SETTING_CAP]);
}

int main(void)
{
    blc_pm_select_internal_32k_crystal();
    cpu_wakeup_init(0);
    wd_32k_stop();
    load_calibration();
    clock_init(0xf20);
    gpio_init(1);
    app_config[0] = 0;
    app_config[2] = 3;
    app_config[1] = 1;
    app_config[9] = 0;
    app_config[CFG_MODE] = MODE_RADIO;
    app_config[CFG_FORGET_PEER] = 0;
    app_config[13] = 0;
    app_config[CFG_CHANNEL_STATS] = 0;
    app_config[CFG_PACKET_COUNTS] = 0;
    random_generator_init();
    read_image_crc();
    load_settings();
    unit_record = load_record(0x1a000, &unit_id, 4);
    init_io();
    reset_queues();
    watchdog_period = 146;
    TIMER2_TICK = 0;
    TIMER_CTRL = (TIMER_CTRL & 0xff8001ffu) | (146u << 9);
    TIMER_CTRL |= 0x40;
    TIMER_CTRL |= 0x800000;
    for (;;) {
        TIMER_STATUS = 8;
        run_cycle();
    }
}

void begin_pairing(void)
{
    pairing_enabled = 1;
    analog_write(60, 1);
}

void end_pairing(void)
{
    pairing_enabled = 0;
    analog_write(60, 0);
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
