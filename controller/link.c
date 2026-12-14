/* Connection state, transmit scheduling and packet reception. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "tx.h"
#include "diagnostics.h"
#include "radio.h"
#include "test_mode.h"
#include "storage.h"

u8 radio_link_state = 0;
u32 link_since = 0;
u8 rf_hop_position = 0;
static u8 link_rx_seq = 0;
static u32 got_response = 0;
u8 payload_seen = 0;

u8 usb_tx_pool[4][80] = {{0}};
u16 packet_counter[2] = {0};
u32 stats_tick = 0;
u16 stat_0x8431DC = 0;

enum {
    PAIRED_RX_WAIT = 550,
    REPORT_CACHE_MS = 900,
    DATA_RADIO_LENGTH = sizeof(Packet) - offsetof(Packet, kind),
    DATA_DMA_LENGTH = DATA_RADIO_LENGTH + 1
};

static PairPacket pair_packet = {.dma_length = PAIR_DMA_LENGTH,
                                 .radio_length = PAIR_RADIO_LENGTH,
                                 .kind = RF_KIND_PAIR,
                                 .receiver_id = 0x0c0c0c0c,
                                 .controller_token = 0x0c0c0c0c};
Packet tx = {
    .dma_length = DATA_DMA_LENGTH, .radio_length = DATA_RADIO_LENGTH, .kind = RF_KIND_DATA};
u8 last_ef = 1;

static int valid_peer_id(u32 id)
{
    if (!id || id == FLASH_ERASED_WORD || id == 32)
        return 0;
    return 1;
}

u8 status_byte(void)
{
    u8 index = target_channel_index;
    u8 state = hop_state;
    if (state == HOP_SYNC)
        return HOP_SYNC_BYTE;
    if (state != HOP_REQUEST || index >= CHANNEL_COUNT || IS_FIXED_HOP(index))
        return 0;
    u8 value = hop_channels[index];
    if (rf_hop_phase == 1)
        value |= HOP_TOGGLE_BIT;
    return value;
}

void link_ack(const u8 *p)
{
    if (*p == HOP_ACK) {
        if (hop_state == HOP_SYNC)
            hop_state = HOP_MONITOR;
        else if (hop_state == HOP_REQUEST)
            advance_handshake();
    }
}

void score_channels(void)
{
    if (hop_state == HOP_MONITOR) {
        ++scan_round_count;
        for (u8 i = 0; i < CHANNEL_COUNT; i++) {
            if (IS_FIXED_HOP(i))
                continue;
            rolling_misses[i] += current_misses[i];
            if (scan_round_count >= SCORE_ROUNDS && rolling_misses[i] >= MISS_THRESHOLD) {
                hop_state = HOP_REQUEST;
                target_channel_index = i;
                hop_holdoff = 0;
                rf_hop_phase = (rf_hop_phase + 1) & 1;
                break;
            }
        }
        if (scan_round_count >= SCORE_ROUNDS) {
            scan_round_count = 0;
            memset(rolling_misses, 0, sizeof rolling_misses);
        }
    } else if (hop_state == HOP_REQUEST) {
        return;
    } else if (hop_state == HOP_COOLDOWN) {
        if (!hop_holdoff || !--hop_holdoff)
            hop_state = HOP_MONITOR;
    } else if (hop_state == HOP_START_DELAY) {
        if (!hop_holdoff || !--hop_holdoff)
            hop_state = HOP_SYNC;
    }
}

void init_link(void)
{
    const u32 token = (tx_settings.id & ~0xffu) | 1;
    pair_packet.controller_token = token;
    LinkToken *p = link_token_copy;
    p->length = sizeof p->token;
    p->token[0] = token;
    p->token[1] = token >> 8;
    p->token[2] = token >> 16;
    p->token[3] = token >> 24;

    peer_id_valid = valid_peer_id(paired_receiver_id);
    if (!peer_id_valid)
        begin_pairing();

    if (!pairing_enabled) {
        radio_link_state = LINK_PAIRED;
        rx_window = PAIRED_RX_WAIT;
        link_since = clock_time();
        connect_timer = 0;
        link_tick = clock_time();
    } else {
        radio_link_state = LINK_PAIRING;
        link_since = clock_time();
    }

    transmit_state = TX_IDLE;
    rf_tx_staged = 0;
    ef_in_flight = 0;
    last_ef = 1;
    emi.state = TONE_IDLE;
    emi.channel = 0;
    emi.power = 0;
}

void init_io(void)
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

void select_direct(void)
{
    desktop_active = PATH_DIRECT_USB;
    if (app_config.mode != MODE_EMI)
        app_config.mode = MODE_USB;
}

void update_path(void)
{
    if (app_config.mode == MODE_EMI)
        return;
    if (!gpio_read(GPIO_PB6)) {
        if ((reg_usb_host_conn & BIT(7)) && (reg_irq_src & FLD_IRQ_USB_PWDN_EN) &&
            (reg_usb_mdev & BIT(2))) {
            if (desktop_active != PATH_USB_IRQ) {
                desktop_active = PATH_USB_IRQ;
                app_config.mode = MODE_RADIO;
            }
        }
    } else if (desktop_active != PATH_GPIO) {
        desktop_active = PATH_GPIO;
        app_config.mode = MODE_RADIO;
    }
    if (previous_path != desktop_active) {
        if (previous_path == PATH_DIRECT_USB)
            request_reboot();
        previous_path = desktop_active;
    }
}

void retire(void)
{
    transmit_state = TX_IDLE;
    if (got_response) {
        power_change();
        peer_miss_count = 0;
        if (radio_link_state < LINK_PAIRED) {
            if (pair_flag) {
                pair_flag = 0;
                if (pair_save_pending && !save_receiver_id())
                    paired_receiver_id = 0;
                radio_link_state = LINK_PAIRED;
                rx_window = PAIRED_RX_WAIT;
                link_seen = 1;
                end_pairing();
                if (!pairing_enabled) {
                    connect_timer = 0;
                    link_tick = clock_time();
                }
            }
            queue_reset(&short_queue);
        } else if (radio_link_state == LINK_PAIRED) {
            if (rf_active_frame_type)
                queue_pop(&short_queue);
            link_seen = 1;
        }
        rf_active_frame_type = 0;
    } else {
        ++current_misses[rf_hop_position];
        if (radio_link_state == LINK_PAIRED && active_ticks)
            --active_ticks;
        ++peer_miss_count;
        /* The receiver timeout path samples the volatile counter twice. */
        (void)peer_miss_count;
        if (peer_miss_count > 2000 && link_seen)
            drop_link();
    }
}

int stage_command(void)
{
    if (!queue_size(&radio_command_queue))
        return 0;
    const Command *item = queue_front(&radio_command_queue);
    u8 length = item->length;
    if (length > REPORT_SIZE) {
        queue_pop(&radio_command_queue);
        return 0;
    }
    tx.radio_length = DATA_RADIO_LENGTH;
    memcpy(tx.body, item->data, length);
    return 1;
}

void prepare_frame(void)
{
    if (radio_link_state != LINK_PAIRED)
        return;
    if (!peer_synced) {
        tx.radio_length = 2 + RF_TRAILER_SIZE;
        tx.body[0] = RF_SYNC;
        /* Sync writes the sequence here and again in the common trailer. */
        tx.body[1] = link_rx_seq;
    } else if (!stage_command()) {
        select_report();
        tx.radio_length = DATA_RADIO_LENGTH;
    }
    const int tail = tx.radio_length - 1 - RF_TRAILER_SIZE;
    tx.body[tail] = link_rx_seq;
    tx.body[tail + 1] = status_byte();
    tx.kind = RF_KIND_DATA;
    tx.dma_length = tx.radio_length + 1;
    if (tx_packet_flag == 1)
        tx.kind |= RF_FAST_FRAME;
    use_access_code(paired_receiver_id, DATA_ACCESS_TAG);
    rf_set_power_level_index(tx_settings.tx_power);
    rf_tx_staged = 1;
}

void service_tx(void)
{
    power_tick();
    if (transmit_state == TX_IDLE) {
        if (radio_link_state <= LINK_PAIRING) {
            use_access_code(DEFAULT_PAIR_ID, PAIR_ACCESS_TAG);
            pair_flag = 0;
            if (radio_link_state == LINK_PAIRING)
                rf_set_power_level_index(tx_settings.pair_power);
            else
                rf_set_power_level_index(tx_settings.tx_power);
            link_seen = 0;
            pair_packet.radio_length = PAIR_RADIO_LENGTH;
            pair_packet.dma_length = PAIR_DMA_LENGTH;
            pair_packet.kind = RF_KIND_PAIR;
            pair_packet.receiver_id = paired_receiver_id;
            rf_tx_source = &pair_packet;
            rf_active_frame_type = RF_KIND_PAIR;
            rf_tx_staged = 1;
        } else if (radio_link_state == LINK_PAIRED) {
            prepare_frame();
            rf_active_frame_type = RF_KIND_DATA;
            rf_tx_source = &tx;
        }
    } else if (transmit_state == TX_RECEIVED) {
        if (radio_link_state == LINK_PAIRED) {
            peer_synced = 1;
            if (hop_state == HOP_IDLE) {
                hop_state = HOP_START_DELAY;
                hop_holdoff = 5;
            }
            active_ticks = 1000;
        }
        parse_response();
        retire();
    } else if (transmit_state == TX_TIMEOUT)
        retire();
}

_attribute_ram_code_sec_ void send_frame(void *src, u32 unused)
{
    (void)unused;
    radio_power();
    rf_set_channel((s8)hop_channels[rf_hop_position], 0);
    RF_START_TICK = clock_time();
    reg_rf_ll_ctrl_3 |= FLD_RF_CMD_SCHEDULE_EN;
    REG_ADDR8(0xf00) = 0x85;
    reg_dma3_addr = (u16)(u32)src;
}

_attribute_ram_code_sec_ void dispatch(void)
{
    if (rf_tx_staged != 1)
        return;
    if (app_config.packet_counts != COUNTS_OFF) {
        if (app_config.packet_counts == COUNTS_RUNNING)
            ++packet_counter[PACKETS_SENT];
        else if (app_config.packet_counts == COUNTS_RESTART) {
            app_config.packet_counts = COUNTS_RUNNING;
            ++packet_counter[PACKETS_SENT];
        }
    }
    transmit_state = TX_SENDING;
    rf_set_tx_rx_off();
    got_response = 0;
    u32 wait = rx_window;
    send_frame(rf_tx_source, wait);
    CLEAR_ALL_RFIRQ_STATUS;
    rf_tx_staged = 0;
    if (ef_in_flight == 1) {
        ef_in_flight = 0;
        last_ef = 1;
    } else
        last_ef = 0;
}

_attribute_ram_code_sec_ void tx_timer(void)
{
    tx_packet_flag = 0;
    if (!peer_synced)
        link_waiting = 1;
    else if (radio_link_state == LINK_PAIRED && active_ticks)
        rf_hop_position = next_channel(0, rf_hop_position);
    dispatch();
}

_attribute_ram_code_sec_ void receive_payload(const Packet *p)
{
    int len = p->radio_length;
    u8 n = len - 1;
    if (n > sizeof p->body)
        return;
    payload_seen = 1;
    if (len > RF_TRAILER_SIZE)
        link_rx_seq = p->body[len - 1 - RF_TRAILER_SIZE];
    if (previous_seq != link_rx_seq) {
        remote_seq_advanced = 1;
        previous_seq = link_rx_seq;
    }
    if (app_config.packet_counts == COUNTS_RUNNING)
        ++packet_counter[PACKETS_RECEIVED];
    if (n <= 1 + RF_TRAILER_SIZE) {
        link_ack(p->body);
        return;
    }

    if (p->report.sync[0] != SYNC_FIRST || p->report.sync[1] != SYNC_SECOND)
        return;
    if (p->report.command != CMD_SPECIAL && p->report.command != CMD_REPORT_STATS &&
        p->report.command != CMD_OUTPUT) {
        if (!report_changed(p->body, n - RF_TRAILER_SIZE))
            return;
        report_timeout = REPORT_CACHE_MS;
        if (p->report.command == CMD_CHANNEL_STATS) {
            if (p->report.value == DIAG_START)
                app_config.channel_stats = 1;
            else if (p->report.value == DIAG_STOP)
                app_config.channel_stats = 0;
            return;
        }
        if (p->report.command == CMD_PACKET_COUNTS) {
            if (p->report.value == DIAG_START) {
                if (app_config.packet_counts == COUNTS_OFF) {
                    u8 cmd[REPORT_SIZE] = PACKET_COUNT_RESET;
                    reset_packet_counts(cmd, COUNTS_RUNNING);
                }
            } else if (p->report.value == DIAG_STOP)
                app_config.packet_counts = COUNTS_OFF;
            return;
        }
    }
    u8 msg[REPORT_SIZE] = {0};
    memcpy(msg, p->body, (u8)(n > REPORT_SIZE ? REPORT_SIZE : n));
    msg[REPORT_SIZE - 1] = report_checksum(msg);
    uart_reply(REPORT_SIZE, msg);
}

_attribute_ram_code_sec_ void radio_irq(void)
{
    u16 status = reg_rf_irq_status;
    if (!status)
        return;
    if (status & FLD_RF_IRQ_TX) {
        transmit_state = TX_WAIT_REPLY;
        reg_rf_irq_status = FLD_RF_IRQ_TX;
        u32 now = clock_time();
        start_rx(now, rx_window);
    }
    if (status & FLD_RF_IRQ_RX) {
        transmit_state = TX_RECEIVED;
        reg_rf_irq_status = FLD_RF_IRQ_RX;
    }
    if (status & FLD_RF_IRQ_FIRST_TIMEOUT) {
        ++rx_window_timeouts;
        transmit_state = TX_TIMEOUT;
        reg_rf_irq_status = FLD_RF_IRQ_FIRST_TIMEOUT;
    }
}

_attribute_ram_code_sec_ int accept_link(const PairPacket *p)
{
    if (radio_link_state == LINK_PAIRING) {
        if (p->kind == RF_KIND_PAIR && p->controller_token == pair_packet.controller_token) {
            pair_flag = 1;
            u32 granted_id = p->receiver_id;
            if (paired_receiver_id != granted_id)
                pair_save_pending = 1;
            else
                pair_save_pending = 0;
            paired_receiver_id = granted_id;
            return 1;
        }
    } else if (radio_link_state == LINK_PAIRED && rf_active_frame_type == RF_KIND_DATA) {
        ++reply_total;
        if (p->kind == RF_KIND_DATA) {
            ++rx_valid_count;
            return 1;
        }
    }
    return 0;
}

_attribute_ram_code_sec_ void parse_response(void)
{
    if (RF_NRF_ESB_PACKET_CRC_OK(receive_buffer.dma) &&
        RF_NRF_ESB_PACKET_LENGTH_OK(receive_buffer.dma)) {
        if (receive_buffer.packet.kind == RF_KIND_PAIR) {
            if (accept_link(&receive_buffer.pairing))
                got_response = 1;
        } else if (receive_buffer.packet.kind == RF_KIND_DATA &&
                   rf_active_frame_type == RF_KIND_DATA) {
            receive_payload(&receive_buffer.packet);
            got_response = 1;
        }
    }
    receive_buffer.dma[0] = 1;
}
