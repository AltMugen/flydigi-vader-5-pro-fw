#ifndef F5_RECEIVER_H
#define F5_RECEIVER_H

#include "app.h"
#include "hopping.h"
#include "io_stats.h"

enum { RECEIVER_VERSION_LO = 0x85, RECEIVER_VERSION_HI = 0x04 };
enum { TIMER_COUNTS_PER_US = SYSTEM_CLOCK_HZ / 1000000, TIMER_COUNTS_PER_MS = SYSTEM_CLOCK_HZ / 1000 };
typedef enum {
    PACKET_COUNTS_OFF, PACKET_COUNTS_RUNNING, PACKET_COUNTS_REPORTED
} ReceiverCountState;

typedef struct {
    u8 initial[3], channel_stats, report_stats;
    ReceiverCountState packet_counts;
    u8 test_enabled;
} ReceiverConfig;
STATIC_ASSERT(receiver_config_size, sizeof(ReceiverConfig) == 7 &&
                                        offsetof(ReceiverConfig, packet_counts) == 5);

extern ReceiverConfig receiver_config;

void init_receiver(void);
void init_io_receiver(void);
void receiver_cycle(void);
void irq_handler(void);

/* Each DMA slot includes the received frame and B80 status bytes. */
enum { RX_SLOT_COUNT = 2, RX_SLOT_BYTES = 80, REPLY_CAPACITY = 35 };

typedef union {
    u8 dma[RX_SLOT_BYTES];
    Packet packet;
    PairPacket pairing;
} RxSlot;
STATIC_ASSERT(rx_slot_size, sizeof(RxSlot) == RX_SLOT_BYTES);

/* The first four bytes of the 20-byte settings record hold the receiver ID. */
typedef struct {
    u32 id;
    u16 reserved_4, pair_code;
    u8 reserved_8[4], rssi_threshold, pair_timeout_s;
    u8 reserved_14[2], power, direct_id, reserved_18[2];
} ReceiverSettings;
STATIC_ASSERT(receiver_settings_layout,
              sizeof(ReceiverSettings) == 20 && offsetof(ReceiverSettings, id) == 0 &&
                  offsetof(ReceiverSettings, pair_code) == 6 &&
                  offsetof(ReceiverSettings, rssi_threshold) == 12 &&
                  offsetof(ReceiverSettings, pair_timeout_s) == 13 &&
                  offsetof(ReceiverSettings, power) == 16 && offsetof(ReceiverSettings, direct_id) == 17);

extern ReceiverSettings settings;
extern volatile u32 receiver_id;
extern u32 pairing_access_code, last_id, peer, pairing_started, pairing_time;
extern u8 pairing, pair_state;
extern int (*pair_callback)(const PairPacket *);

int check_id(const PairPacket *request);
int accept_pair(const RxSlot *rx);
void expire_pairing(void);

/* Replies share a single TX buffer across pairing and data frames. */
typedef struct {
    u32 dma_length;
    u8 length, type, payload[58];
} Response;
STATIC_ASSERT(response_layout, sizeof(Response) == 64 && offsetof(Response, payload) == 6);

extern RxSlot slots[RX_SLOT_COUNT];
extern RxSlot *volatile frame;
extern Response response _attribute_aligned_(4);
extern u8 link_code, sequence, reply_size, reply_bytes[REPLY_CAPACITY];

void tx_done(void);
void rx_done(void);
int parse_frame(RxSlot *rx);
void route_input(u8 *data, u8 n);
void prepare_reply(u8 *p, u8 n);
void short_reply(void);
void start_response(int length);

/* Link timing and channel selection. */
typedef enum { LINK_STARTUP, LINK_MONITOR } LinkPhase;
typedef enum { CHANNEL_INDEX = 1, CHANNEL_NUMBER = 2 } ChannelQuery;
STATIC_ASSERT(link_phase_size, sizeof(LinkPhase) == 1);
enum { STARTUP_TICKS = 60000, DISCONNECT_TICKS = 2000 };
extern TxPhase phase;
extern u8 link_established, link_tick_ready, received;
extern LinkPhase link_phase;
extern u8 link_active, alternate, data_frame_seen, response_sync_seen;
extern u16 timer_period, startup_delay, disconnect_delay, hold_ticks;
extern volatile int idle_time_ms;
extern u32 last_tick, active_tx_total;
extern volatile u8 channel_index, last_channel, hop_option;
extern u8 last_request, confirmations, last_rx_rssi, recent_pair_rssi;
extern u32 smoothed_rssi;

void setup_radio(void);
void service_radio(void);
void listen(void);
void tune(s8 channel, u16 flags);
void update_channel(u8 *data, u8 n);
u8 channel_info(ChannelQuery item);
u8 get_rssi(void);
void service_link(void);
void reset_link(void);
void tick_link(void);
void tick_connected(void);
void timer_tick(void);

/* Link statistics. */
extern PacketCounts tx_rx_counts;
extern u16 rx_valid_total, rx_frame_irqs, tx_count, link_events, fast_slot_count, slow_ticks;
extern u16 fast_frame_total, normal_frames;
/* No use beyond the one-second reset at these zero-based positions is known. */
extern u16 interval_io_slot_06, io_counter_12;
extern u32 stats_start_tick;

void reset_stats(void);
const u16 *get_stats(void);

#endif
