/* Connection state, transmit scheduling and packet reception. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "tx.h"
#include "diagnostics.h"
#include "radio.h"
#include "test_mode.h"
#include "storage.h"

u32 link_tick;
u8 pairing_enabled, link_waiting, link_seen;
static u8 previous_seq;
static volatile u16 peer_miss_count;
u32 reply_total, rx_valid_count;
volatile TxPhase transmit_state = TX_IDLE;
static const void *volatile rf_tx_source;
static volatile u8 last_ef = 1;

static u8 pair_flag;
static u8 peer_id_valid;
static u8 pair_save_pending;
u8 peer_synced;
u16 connect_timer;
u16 active_ticks;
u8 remote_seq_advanced;
static u8 rf_active_frame_type;

RadioLinkState radio_link_state = LINK_INITIAL;
u32 link_since;
static u8 link_rx_seq;
static u32 got_response;
u8 payload_seen;

PacketCounts packet_counter;

enum {
    PAIRED_RX_WAIT = 550,
    REPORT_CACHE_MS = 900,
    DATA_RADIO_LENGTH = sizeof(Packet) - offsetof(Packet, kind)
};

static PairPacket pair_packet _attribute_aligned_(4) = {
    .dma_length = PAIR_DMA_LENGTH,
    .radio_length = PAIR_RADIO_LENGTH,
    .kind = RF_KIND_PAIR,
    .receiver_id = 0x0c0c0c0c,
    .controller_token = 0x0c0c0c0c,
};

/* Only the foreground changes next_slot. The timer may consume the
 * published slot at any point while the other one is being filled. */
static Packet tx[2] _attribute_aligned_(4);
static u8 next_slot;

static int valid_peer_id(u32 id)
{
    return id && id != FLASH_ERASED_WORD && id != 32;
}

void init_link(void)
{
    pair_packet.controller_token = (tx_settings.id & ~0xffu) | 1;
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
    rf_tx_source = NULL;
    next_slot = 0;
    last_ef = 1;
    reset_tone();
}

static void retire(void)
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
        if (peer_miss_count > 2000 && link_seen)
            drop_link();
    }
}

static int stage_command(Packet *packet)
{
    const Command *item = queue_front(&radio_command_queue);
    if (!item)
        return 0;
    u8 length = item->length;
    if (length > REPORT_SIZE) {
        queue_pop(&radio_command_queue);
        return 0;
    }
    memcpy(packet->body, item->data, length);
    if (length < REPORT_SIZE)
        memset(packet->body + length, 0, REPORT_SIZE - length);
    return 1;
}

/* The SDK's IRQ helpers access a volatile register. Keep the non-volatile
 * packet copy between the revision reads and before publishing its address. */
static inline void compiler_barrier(void)
{
    __asm__ volatile("" ::: "memory");
}

static void prepare_frame(void)
{
    Packet *packet = &tx[next_slot];
    ReportCache *cache = NULL;
    u8 revision = uart_revision;
    compiler_barrier();

    packet->kind = RF_KIND_DATA;
    packet->radio_length = DATA_RADIO_LENGTH;
    if (!peer_synced) {
        packet->radio_length = 2 + RF_TRAILER_SIZE;
        packet->body[0] = RF_SYNC;
    } else if (!stage_command(packet)) {
        cache = select_report(rf_tx_source, last_ef);
        if (!cache)
            return;
        packet->report = cache->report;
    }
    const int tail = packet->radio_length - 1 - RF_TRAILER_SIZE;
    packet->body[tail] = link_rx_seq;
    packet->body[tail + 1] = status_byte();
    packet->dma_length = packet->radio_length + 1;

    /* If the timer started DMA or UART changed the input during the copy,
     * discard this attempt. The next cycle will retry with fresh input. */
    compiler_barrier();
    u8 irq = irq_disable();
    if (transmit_state == TX_IDLE && uart_revision == revision) {
        if (!rf_tx_source) {
            use_access_code(paired_receiver_id, DATA_ACCESS_TAG);
            rf_set_power_level_index(tx_settings.tx_power);
        }
        if (cache)
            cache->pending = 0;
        rf_active_frame_type = RF_KIND_DATA;
        next_slot ^= 1;
        rf_tx_source = packet;
    }
    irq_restore(irq);
}

static void prepare_pair(void)
{
    u8 irq = irq_disable();
    if (transmit_state == TX_IDLE && rf_tx_source != &pair_packet) {
        use_access_code(DEFAULT_PAIR_ID, PAIR_ACCESS_TAG);
        u8 power = radio_link_state == LINK_PAIRING ? tx_settings.pair_power : tx_settings.tx_power;
        rf_set_power_level_index(power);
        pair_flag = 0;
        link_seen = 0;
        pair_packet.receiver_id = paired_receiver_id;
        rf_active_frame_type = RF_KIND_PAIR;
        compiler_barrier();
        rf_tx_source = &pair_packet;
    }
    irq_restore(irq);
}

void service_tx(void)
{
    power_tick();
    if (transmit_state == TX_IDLE) {
        if (radio_link_state <= LINK_PAIRING)
            prepare_pair();
        else if (radio_link_state == LINK_PAIRED)
            prepare_frame();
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

static _attribute_ram_code_sec_ void dispatch(void)
{
    const void *source = rf_tx_source;
    if (!source || transmit_state != TX_IDLE)
        return;
    rf_tx_source = NULL;
    const Packet *packet = source;
    last_ef = source != &pair_packet && packet->radio_length == DATA_RADIO_LENGTH &&
              packet->report.command == CMD_EF;
    if (app_config.packet_counts == COUNTS_RESTART)
        app_config.packet_counts = COUNTS_RUNNING;
    if (app_config.packet_counts == COUNTS_RUNNING)
        ++packet_counter.sent;
    transmit_state = TX_SENDING;
    rf_set_tx_rx_off();
    got_response = 0;
    send_frame(source);
    CLEAR_ALL_RFIRQ_STATUS;
}

_attribute_ram_code_sec_ void tx_timer(void)
{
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
        ++packet_counter.received;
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

_attribute_ram_code_sec_ int accept_link(const PairPacket *p)
{
    if (radio_link_state == LINK_PAIRING) {
        if (p->kind == RF_KIND_PAIR && p->controller_token == pair_packet.controller_token) {
            pair_flag = 1;
            u32 granted_id = p->receiver_id;
            pair_save_pending = paired_receiver_id != granted_id;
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
