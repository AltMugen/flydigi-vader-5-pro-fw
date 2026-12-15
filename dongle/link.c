#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "radio.h"
#include "storage.h"

u32 peer = 0;
u16 rx_bad_checksums = 0;

ReceiverSettings settings;
u8 reply_size;
u32 session_tick;

volatile u8 hop_option = HOP_TOGGLE_BIT;

void tick_connected(void)
{
    commit_response();
    /* While transmitting, tx_done will resume listening. */
    if (phase == TX_SENDING) {
        channel_index = next_hop(hop_option, channel_index);
        return;
    }
    channel_index = next_hop(hop_option, channel_index);
    listen();
}

void service_radio(void)
{
    power_tick();
    if (clock_time_exceed(last_tick, 1000)) {
        last_tick = clock_time();
        ++idle_time_ms;
        if (idle_time_ms > 18) {
            if (!pairing) {
                idle_time_ms = 14;
                use_access_code(receiver_id, DATA_ACCESS_TAG);
            } else {
                idle_time_ms = 17;
                if (alternate) {
                    alternate = 0;
                    use_access_code(pairing_access_code, PAIR_ACCESS_TAG);
                } else {
                    alternate = 1;
                    use_access_code(receiver_id, DATA_ACCESS_TAG);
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
                    rf_set_rxmode();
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
    tx_rx_counts[PACKETS_SENT] = 0;
    tx_rx_counts[PACKETS_RECEIVED] = 0;
}

const u16 *get_stats(void)
{
    return tx_rx_counts;
}

/* Reflected CRC-16 (polynomial 0x1021) over the ID in flash byte order. */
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
    u8 *record = (u8 *)&settings;
    flash_read_page(SETTINGS_BASE, sizeof settings, record);
    if (settings.id == FLASH_ERASED_WORD) {
        generate_device_id(record);
        settings.direct_id = 0;
    }
    if (settings.direct_id == 1)
        receiver_id = settings.id;
    else {
        /* Encode each pair of CRC bits followed by its complement. */
        u16 crc = address_crc(record, sizeof settings.id);
        u32 code = 0;
        for (int i = 0; i < 16; i += 2) {
            u8 bits = (crc >> i) & 3;
            code = (code << 4) | ((bits << 2) | (~bits & 3));
        }
        receiver_id = code;
    }
    /* The receiver reads the selected code back on both paths. */
    (void)receiver_id;
    /* Pairing encodes one bit at a time, least significant bit first. */
    if (settings.pair_code != 0xffff) {
        pairing_access_code = 0;
        for (u8 i = 0; i < 16; ++i) {
            u8 bit = (settings.pair_code >> i) & 1;
            pairing_access_code = (pairing_access_code << 2) | (bit ? 1 : 2);
        }
    }
    if (settings.rssi_threshold == FLASH_ERASED_BYTE)
        settings.rssi_threshold = 0;
    if (!settings.pair_timeout_s || settings.pair_timeout_s == FLASH_ERASED_BYTE)
        settings.pair_timeout_s = 30;
    /* The default matches a B80 power code. No later read is visible. */
    if (!settings.power || settings.power == FLASH_ERASED_BYTE)
        settings.power = RF_POWER_N0p22dBm;
}
