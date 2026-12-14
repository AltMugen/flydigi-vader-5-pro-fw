#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "radio.h"
#include "storage.h"

volatile u8 hop_option = HOP_TOGGLE_BIT;

void tick_connected(void)
{
    commit_response();
    if (phase == TX_SENDING) {
        (void)hop_option;
        channel_index = (u8)((channel_index + 1) % CHANNEL_COUNT);
    } else {
        (void)hop_option;
        channel_index = (u8)((channel_index + 1) % CHANNEL_COUNT);
        listen();
    }
}

void service_radio(void)
{
    power_tick();
    if (clock_time_exceed(last_tick, 1000)) {
        last_tick = clock_time();
        ++idle_time;
        if (idle_time > 18) {
            if (!pairing) {
                idle_time = 14;
                use_access_code(access_id, DATA_ACCESS_TAG);
            } else {
                idle_time = 17;
                if (alternate) {
                    alternate = 0;
                    use_access_code(pair_id, PAIR_ACCESS_TAG);
                } else {
                    alternate = 1;
                    use_access_code(access_id, DATA_ACCESS_TAG);
                }
                rf_set_tx_rx_off();
                if (power_ctrl_state == 2) {
                    power_ctrl_state = 1;
                    radio_power();
                    start_response(1);
                } else {
                    power_ctrl_state = 1;
                    radio_power();
                    tune(channel_index, 0x8000);
                    reg_rf_ll_ctrl_0 = 0x45;
                    REG_ADDR8(0x428) = 0x81;
                    reg_rf_ll_ctrl_0 = 0x65;
                }
            }
        }
    }
}

void prepare_reply(u8 *p, u8 n)
{
    if (n && p) {
        reply_size = n;
        p[n - RF_TRAILER_SIZE] = sequence;
        memcpy(reply_bytes, p, n);
    } else {
        reply_size = 3;
        reply_bytes[0] = link_code;
        reply_bytes[1] = sequence;
        reply_bytes[2] = 0;
    }
}

void reset_stats(void)
{
    packet_stats.tx = 0;
    packet_stats.rx = 0;
}

const PacketStats *get_stats(void)
{
    return &packet_stats;
}

static inline u16 address_crc(const u8 *p, int n)
{
    u16 crc = 0xffff;
    while (n--) {
        unsigned v = *p++;
        for (int j = 0; j < 8; ++j) {
            int bit = (crc ^ v) & 1;
            crc >>= 1;
            if (bit)
                crc ^= 0x8408;
            v >>= 1;
        }
    }
    return crc;
}

void init_receiver(void)
{
    u32 address = (u32)settings.bytes;
    flash_read_page(SETTINGS_BASE, sizeof settings, (u8 *)address);
    if (settings.id == FLASH_ERASED_WORD) {
        fill_random(sizeof settings.id, (u8 *)address);
        flash_write_page(SETTINGS_BASE, sizeof settings.id, (u8 *)address);
        settings.direct = 0;
    }
    if (settings.direct == 1)
        access_id = settings.id;
    else {
        u16 crc = address_crc((u8 *)address, sizeof settings.id);
        u32 code = 0;
        for (int i = 0; i < 16; i += 2) {
            u8 bits = (crc >> i) & 3;
            code = (code << 4) | ((bits << 2) | (~bits & 3));
        }
        access_id = code;
    }
    /* The receiver reads the selected code back on both paths. */
    (void)access_id;
    if (settings.pair != 0xffff) {
        pair_id = 0;
        for (u8 i = 0; i < 16; ++i)
            pair_id = (pair_id << 2) | (((settings.pair >> i) & 1) ? 1 : 2);
    }
    if (settings.threshold == FLASH_ERASED_BYTE)
        settings.threshold = 0;
    if (!settings.timeout || settings.timeout == FLASH_ERASED_BYTE)
        settings.timeout = 30;
    if (!settings.power || settings.power == FLASH_ERASED_BYTE)
        settings.power = 0xa4;
}
