/* Connection state, transmit scheduling and packet reception. */
#include <stdbool.h>
#include <string.h>
#include "driver.h"
#include "app.h"
#include "b80_registers.h"
#include "storage.h"

volatile u32 rx_wait = 350;
u8 channels[12] = {5, 28, 56, 40, 8, 32, 75, 12, 36, 68};
PairPacket pair_packet = {.fields = {11, 10, 1, {.raw = 0x0c0c0c0c}, 0x0c0c0c0c}};
Packet tx = {36, 35, 2, {0}};
u8 last_ef = 1;

typedef struct {
    u8 dma[4], len, kind, body[58];
} RxPacket;

static int valid_peer_id(u32 id)
{
    if (id != 0 && id != ~0u && id != 32)
        return 1;
    return 0;
}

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

void link_ack(u8 *p)
{
    if (*p == 0xab) {
        if (handshake == 17)
            handshake = 1;
        else if (handshake == 2)
            advance_handshake();
    }
}

void score_channels(void)
{
    if (handshake == 1) {
        ++scan_round;
        for (u8 i = 0; i < CHANNEL_COUNT; i++) {
            if (i == 0 || i == 3 || i == 6)
                continue;
            total_misses[i] += channel_misses[i];
            if (scan_round >= SCORE_ROUNDS && total_misses[i] >= MISS_THRESHOLD) {
                handshake = 2;
                band_mode = i;
                countdown = 0;
                boost = (boost + 1) & 1;
                break;
            }
        }
        if (scan_round >= 2) {
            scan_round = 0;
            memset(total_misses, 0, sizeof total_misses);
        }
    } else if (handshake == 2) {
        return;
    } else if (handshake == 3) {
        if (!countdown || !--countdown)
            handshake = 1;
    } else if (handshake == 16) {
        if (!countdown || !--countdown)
            handshake = 17;
    }
}

void init_link(void)
{
    u32 token = (tx_settings.id & ~255u) | 1;
    pair_packet.fields.token = token;
    u8 *p = link_params;
    p[0] = 4;
    p[3] = token;
    p[4] = token >> 8;
    p[5] = token >> 16;
    p[6] = token >> 24;

    if (valid_peer_id(unit_id.raw)) {
        known_peer = 1;
    } else {
        known_peer = 0;
        begin_pairing();
    }

    if (!pairing_enabled) {
        link_state = LINK_PAIRED;
        rx_wait = PAIRED_RX_WAIT;
        state_tick = SYSTEM_TICK;
        link_timer = 0;
        link_tick = SYSTEM_TICK;
    } else {
        link_state = LINK_PAIRING;
        state_tick = SYSTEM_TICK;
    }

    tx_phase = TX_IDLE;
    ready = 0;
    sending_ef = 0;
    last_ef = 1;
    emi_state[0] = 0;
    emi_state[1] = 0;
    emi_state[2] = 0;
}

void init_io(void)
{
    radio_init();
    init_link();
    timer0_set_mode(0, 0, 48000);
    timer_start(0);
    setup_usb();
    configure_uart();
    pm_set_suspend_power_cfg(2, 1);
    (void)IRQ_ENABLE;
    IRQ_ENABLE = 1;
    system_ready = 1;
    system_tick = SYSTEM_TICK;
    start_state = 6;
    gpio_set_func(0x140, 255);
    GPIO_B_OUTPUT_ENABLE |= 64;
    gpio_set_input_en(0x140, 1);
    gpio_setup_up_down_resistor(0x140, 3);
    cpu_set_gpio_wakeup(0x101, 1, 1);
    gpio_set_input_en(0x101, 1);
    gpio_setup_up_down_resistor(0x101, 2);
}

void select_direct(void)
{
    desktop_active = PATH_DIRECT_USB;
    if (app_config[CFG_MODE] != MODE_EMI)
        app_config[CFG_MODE] = MODE_USB;
}

void update_path(void)
{
    if (app_config[CFG_MODE] == MODE_EMI)
        return;
    if (!(GPIO_B_IN & 64)) {
        if ((USB_HOST_CONNECTED & 128) && (IRQ_SOURCE & 8) && (USB_MDEV & 4)) {
            if (desktop_active != PATH_USB_IRQ) {
                desktop_active = PATH_USB_IRQ;
                app_config[CFG_MODE] = MODE_RADIO;
            }
        }
    } else if (desktop_active != PATH_GPIO) {
        desktop_active = PATH_GPIO;
        app_config[CFG_MODE] = MODE_RADIO;
    }
    if (previous_path != desktop_active) {
        if (previous_path == PATH_DIRECT_USB)
            request_reboot();
        previous_path = desktop_active;
    }
}

void retire(void)
{
    tx_phase = TX_IDLE;
    if (have_reply) {
        if (power_state == 1)
            power_state = 0;
        else
            power_state = 2;
        unanswered = 0;
        if (link_state < LINK_PAIRED) {
            if (pair_flag) {
                pair_flag = 0;
                if (peer_changed && !save_unit())
                    unit_id.raw = 0;
                link_state = LINK_PAIRED;
                rx_wait = 550;
                link_seen = 1;
                end_pairing();
                if (!pairing_enabled) {
                    link_timer = 0;
                    link_tick = SYSTEM_TICK;
                }
            }
            queue_reset(&queue1);
        } else if (link_state == LINK_PAIRED) {
            if (active_kind)
                queue_pop(&queue1);
            link_seen = 1;
        }
        active_kind = 0;
    } else {
        ++channel_misses[channel_idx];
        if (link_state == LINK_PAIRED && tick_window)
            --tick_window;
        ++unanswered;
        (void)unanswered;
        if (unanswered > 2000 && link_seen)
            drop_link();
    }
}

int stage_command(void)
{
    if (queue_size(&radio_command_queue)) {
        u8 *item = queue_front(&radio_command_queue);
        u8 length = item[0];
        if (length > 32) {
            queue_pop(&radio_command_queue);
        } else {
            tx.radio_length = 35;
            memcpy(tx.body, item + 2, length);
            return 1;
        }
    }
    return 0;
}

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
            pair_packet.fields.radio_length = 10;
            pair_packet.fields.dma_length = 11;
            pair_packet.fields.kind = 1;
            pair_packet.fields.peer.halves[0] = unit_id.halves[0];
            pair_packet.fields.peer.halves[1] = unit_id.halves[1];
            tx_ptr = &pair_packet;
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

_attribute_ram_code_sec_ void send_frame(void *src, u32 unused)
{
    (void)unused;
    radio_power();
    rf_set_channel((s8)channels[channel_idx], 0);
    RF_START_TICK = SYSTEM_TICK;
    RF_LL_CTRL3 |= 4;
    REG8(0x800f00) = 0x85;
    DMA3_ADDRESS = (u16)(u32)src;
}

_attribute_ram_code_sec_ void dispatch(void)
{
    if (ready == 1) {
        if (app_config[CFG_PACKET_COUNTS]) {
            if (app_config[CFG_PACKET_COUNTS] == 1)
                ++packet_counter.sent;
            else if (app_config[CFG_PACKET_COUNTS] == 3) {
                app_config[CFG_PACKET_COUNTS] = 1;
                ++packet_counter.sent;
            }
        }
        tx_phase = TX_SENDING;
        rf_set_tx_rx_off();
        have_reply = 0;
        u32 wait = rx_wait;
        send_frame(tx_ptr, wait);
        RF_IRQ_STATUS = 0xffff;
        ready = 0;
        if (sending_ef == 1) {
            sending_ef = 0;
            last_ef = 1;
        } else
            last_ef = 0;
    }
}

_attribute_ram_code_sec_ void tx_timer(void)
{
    link_flag = 0;
    if (!link_up)
        link_wait = 1;
    else if (link_state == LINK_PAIRED && tick_window)
        channel_idx = next_channel(0, channel_idx);
    dispatch();
}

_attribute_ram_code_sec_ void receive_payload(u8 *frame)
{
    int len = frame[4];
    u8 n = len - 1;
    if (n > 34)
        return;
    rx_seen = 1;
    if (len > 2)
        remote_seq = frame[len + 3];
    if (previous_seq != remote_seq) {
        seq_changed = 1;
        previous_seq = remote_seq;
    }
    if (app_config[CFG_PACKET_COUNTS] == 1)
        ++packet_counter.received;
    if (n < 4) {
        link_ack(frame + 6);
        return;
    }
    const RxPacket *p = (const RxPacket *)frame;
    bool first_sync = false;
    if (p->body[0] == SYNC_FIRST)
        first_sync = true;
    if (!first_sync || p->body[1] != SYNC_SECOND)
        return;
    if (p->body[2] != 0x12 && p->body[2] != 0xfa && p->body[2] != CMD_OUTPUT) {
        if (!report_changed(frame + 6, n - 2))
            return;
        report_timer = 900;
        if (p->body[2] == CMD_CHANNEL_STATS) {
            if (p->body[4] == 1)
                app_config[CFG_CHANNEL_STATS] = 1;
            else if (p->body[4] == 2)
                app_config[CFG_CHANNEL_STATS] = 0;
            return;
        }
        if (p->body[2] == CMD_PACKET_COUNTS) {
            if (p->body[4] == 1) {
                if (!app_config[CFG_PACKET_COUNTS]) {
                    u8 ack[REPORT_SIZE] = {0};
                    ack[0] = SYNC_FIRST;
                    ack[1] = SYNC_SECOND;
                    ack[2] = CMD_PACKET_COUNTS;
                    ack[3] = 6;
                    ack[4] = 3;
                    if (queue_command(&radio_command_queue, ack, REPORT_SIZE)) {
                        app_config[CFG_PACKET_COUNTS] = 1;
                        packet_counter.sent = 0;
                        packet_counter.received = 0;
                        count_start = SYSTEM_TICK;
                    }
                }
            } else if (p->body[4] == 2)
                app_config[CFG_PACKET_COUNTS] = 0;
            return;
        }
    }
    u8 msg[REPORT_SIZE] = {0};
    memcpy(msg, frame + 6, (u8)(n > 32 ? 32 : n));
    msg[REPORT_SIZE - 1] = byte_sum(msg + 2, REPORT_SUM_BYTES);
    uart_reply(REPORT_SIZE, msg);
}

_attribute_ram_code_sec_ void radio_irq(void)
{
    u16 status = RF_IRQ_STATUS;
    if (!status)
        return;
    if (status & RF_IRQ_TX) {
        u32 now, wait;
        tx_phase = TX_WAIT_REPLY;
        RF_IRQ_STATUS = RF_IRQ_TX;
        now = SYSTEM_TICK;
        wait = rx_wait;
        REG8(0x800f00) = 0x80;
        RF_WAIT_TICKS = wait - 1;
        RF_START_TICK = now;
        RF_LL_CTRL3 |= 4;
        REG16(0x800f00) = 0x3f86;
    }
    if (status & RF_IRQ_RX) {
        tx_phase = TX_RECEIVED;
        RF_IRQ_STATUS = RF_IRQ_RX;
    }
    if (status & RF_IRQ_TIMEOUT) {
        ++timeout_count;
        tx_phase = TX_TIMEOUT;
        RF_IRQ_STATUS = RF_IRQ_TIMEOUT;
    }
}

_attribute_ram_code_sec_ int accept_link(u8 *buf)
{
    const PairFields *p = (const PairFields *)buf;
    if (link_state == LINK_PAIRING) {
        if (p->kind == 1 && p->token == pair_packet.fields.token) {
            pair_flag = 1;
            if (unit_id.raw != p->peer.raw)
                peer_changed = 1;
            else
                peer_changed = 0;
            unit_id.raw = p->peer.raw;
            return 1;
        }
    } else if (link_state == LINK_PAIRED && active_kind == 2) {
        ++response_count;
        if (p->kind == 2) {
            ++accepted_count;
            return 1;
        }
    }
    return 0;
}

_attribute_ram_code_sec_ void parse_response(void)
{
    u8 *p = receive_buffer;
    if (!(p[(u16)(REG8(p) + 3)] & 1) && p[0] == (p[4] & 63) + 11) {
        if (p[5] == 1) {
            if (accept_link(p))
                have_reply = 1;
        } else if (p[5] == 2 && active_kind == 2) {
            receive_payload(p);
            have_reply = 1;
        }
    }
    p[0] = 1;
}
