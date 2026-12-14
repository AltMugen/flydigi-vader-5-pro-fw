#ifndef F5_RECEIVER_H
#define F5_RECEIVER_H

#include "app.h"

enum { RECEIVER_VERSION_LO = 0x85, RECEIVER_VERSION_HI = 0x04 };
enum { TIMER_COUNTS_PER_US = SYSTEM_CLOCK_HZ / 1000000, TIMER_COUNTS_PER_MS = SYSTEM_CLOCK_HZ / 1000 };
enum { PACKET_COUNTS_OFF, PACKET_COUNTS_RUNNING, PACKET_COUNTS_REPORTED };

typedef struct {
    u8 initial[3], channel_stats, report_stats, packet_counts, test_enabled;
} ReceiverConfig;
STATIC_ASSERT(receiver_config_size, sizeof(ReceiverConfig) == 7);

typedef struct {
    u8 phase, channel, power;
} TestMode;

extern ReceiverConfig receiver_config;
extern TestMode test_mode;

void init_receiver(void);
void init_io_receiver(void);
void receiver_cycle(void);
void irq_handler(void);
void fill_random(int n, u8 *dst);

/* Flash settings and pairing. */
typedef union {
    u8 bytes[20];
    struct {
        u32 id;
        u16 reserved, pair;
        u8 options[4], threshold, timeout, extra[2], power, direct;
    };
} ReceiverSettings;
STATIC_ASSERT(receiver_settings_layout,
              sizeof(ReceiverSettings) == 20 && offsetof(ReceiverSettings, pair) == 6 &&
                  offsetof(ReceiverSettings, threshold) == 12 &&
                  offsetof(ReceiverSettings, power) == 16 && offsetof(ReceiverSettings, direct) == 17);

extern ReceiverSettings settings _attribute_aligned_(4);
extern volatile u32 access_id;
extern u32 pair_id, last_id, peer, pair_start, pairing_time;
extern u8 pairing, pair_state;
extern int (*pair_callback)(const u8 *);

int check_id(const u8 *p);
int accept_pair(u8 *p);
void expire_pairing(void);

/* Each DMA slot includes the received frame and B80 status bytes. */
enum { RX_SLOT_COUNT = 2, RX_SLOT_BYTES = 80, REPLY_CAPACITY = 35 };

typedef struct {
    u32 dma_length;
    u8 length, type, payload[58];
} Response;
STATIC_ASSERT(response_layout, sizeof(Response) == 64 && offsetof(Response, payload) == 6);

extern u8 secondary[REPLY_CAPACITY] _attribute_aligned_(4);
extern u8 slots[RX_SLOT_COUNT][RX_SLOT_BYTES];
extern u32 slot;
extern u8 *volatile frame;
extern Response response _attribute_aligned_(4);
extern u8 link_code, sequence, reply_size, reply_bytes[REPLY_CAPACITY];

void tx_done(void);
void rx_done(void);
int verify_frame(u8 *data);
int parse_frame(u8 *p);
void route_input(u8 *data, u8 n);
void prepare_reply(u8 *p, u8 n);
void short_reply(void);
void start_response(int length);

/* Link timing and channel selection. */
extern u8 phase, connected, timed_out, received;
extern u8 link_phase, link_active, alternate, saw_data, saw_sync;
extern u16 timer_period, startup_delay, disconnect_delay, hold_ticks;
extern volatile int idle_time;
extern u32 last_tick, active_tx;
extern u8 hop_channels[CHANNEL_COUNT] _attribute_aligned_(4);
extern volatile u8 channel_index, last_channel, hop_option;
extern u8 last_request, confirmations, rssi, last_rssi;
extern u32 smooth_rssi;

void setup_radio(void);
void service_radio(void);
void listen(void);
void tune(s8 channel, u16 flags);
void reset_channels(void);
void rotate_channel(u8 old);
void update_channel(u8 *data, u8 n);
u8 channel_info(u8 item);
u8 get_rssi(void);
void service_link(void);
void reset_link(void);
void tick_link(void);
void tick_connected(void);
void timer_tick(void);
void restart_timer(u8 fast);

/* Link statistics. */
typedef struct {
    u16 tx, rx;
} PacketStats;

extern PacketStats packet_stats _attribute_aligned_(4);
extern u16 rx_frames, rx_count, tx_count, links, fast_ticks, slow_ticks;
extern u16 fast_frames, normal_frames, timeouts, errors, events, usb_count;
extern u32 stats_time;

void reset_stats(void);
const PacketStats *get_stats(void);

#endif
