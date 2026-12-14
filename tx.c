/* Main-loop side of the stock transmitter. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "packet.h"
#include "rf_layout.h"

extern void *memcpy(void *, const void *, unsigned);
extern void rf_set_power_level_index(u8);
extern void select_report(void);
extern void parse_response(void), retire(void);
extern u8 link_state, link_up, link_flag, ready, tx_phase, active_kind;
extern u8 remote_seq, pair_flag, link_seen, channel_idx;
extern u8 band_mode, handshake, countdown, boost, channels[];
extern int power_state;
extern u16 tick_window;
extern volatile u32 last_tick;
extern void *tx_ptr;

FN(status_byte)
u8 status_byte(void)
{
    u8 mode = band_mode;
    u8 state = handshake;
    if (state == 17)
        return 240;
    if (state != 2 || mode > 9 || !mode || mode == 3)
        return 0;
    if (mode == 6)
        return 0;
    u8 value = channels[mode];
    if (boost == 1)
        value |= 0x80;
    return value;
}

FN(stage_command)
int stage_command(void)
{
    if (queue_size(&command_queue)) {
        u8 *item = queue_front(&command_queue);
        u8 length = item[0];
        if (length > 32) {
            queue_pop(&command_queue);
        } else {
            tx.radio_length = 35;
            memcpy(tx.body, item + 2, length);
            return 1;
        }
    }
    return 0;
}

FN(prepare_frame)
void prepare_frame(void)
{
    if (link_state == LINK_PAIRED) {
        if (!link_up) {
            tx.radio_length = 4;
            tx.body[0] = 0xaa;
            tx.body[1] = remote_seq;
        } else if (!stage_command()) {
            select_report();
            tx.radio_length = 35;
        }
        tx.body[tx.radio_length - 3] = remote_seq;
        tx.body[tx.radio_length - 2] = status_byte();
        tx.kind = 2;
        tx.dma_length = tx.radio_length + 1;
        if (link_flag == 1)
            tx.kind |= 0x80;
        RF_ACCESS_CODE = (unit_id.raw & ~255u) | 0x77;
        RF_ACCESS_BYTE = unit_id.raw;
        rf_set_power_level_index(tx_settings.bytes[SETTING_TX_POWER]);
        ready = 1;
    }
}

FN(service_tx)
void service_tx(void)
{
    u32 previous = last_tick;
    if ((SYSTEM_TICK - previous) > TICKS_MS(2000)) {
        last_tick = SYSTEM_TICK;
        power_state = 1;
    }
    if (tx_phase == TX_IDLE) {
        if (link_state <= LINK_PAIRING) {
            RF_ACCESS_CODE = 0x39517671;
            RF_ACCESS_BYTE = 149;
            pair_flag = 0;
            if (link_state == LINK_PAIRING)
                rf_set_power_level_index(tx_settings.bytes[SETTING_PAIR_POWER]);
            else
                rf_set_power_level_index(tx_settings.bytes[SETTING_TX_POWER]);
            link_seen = 0;
            pairing.fields.radio_length = 10;
            pairing.fields.dma_length = 11;
            pairing.fields.kind = 1;
            pairing.fields.peer.halves[0] = unit_id.halves[0];
            pairing.fields.peer.halves[1] = unit_id.halves[1];
            tx_ptr = &pairing;
            active_kind = 1;
            ready = 1;
        } else if (link_state == LINK_PAIRED) {
            prepare_frame();
            active_kind = 2;
            tx_ptr = &tx;
        }
    } else if (tx_phase == TX_RECEIVED) {
        if (link_state == LINK_PAIRED) {
            link_up = 1;
            if (!handshake) {
                handshake = 16;
                countdown = 5;
            }
            tick_window = 1000;
        }
        parse_response();
        retire();
    } else if (tx_phase == TX_TIMEOUT)
        retire();
}
