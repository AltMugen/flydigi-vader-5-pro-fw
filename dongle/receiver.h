#ifndef RECEIVER_H
#define RECEIVER_H
#include "app.h"

/* Each DMA slot includes the received frame and B80 status bytes. */
enum { RX_SLOT_COUNT = 2, RX_SLOT_BYTES = 80, REPLY_CAPACITY = 35 };
enum { TIMER_COUNTS_PER_US = SYSTEM_CLOCK_HZ / 1000000, TIMER_COUNTS_PER_MS = SYSTEM_CLOCK_HZ / 1000 };
enum { REPORT_STATS_RUNNING = 2, COUNT_START = 1, COUNT_REPORT = 2 };
enum { REPORT_STATS_RESET, REPORT_RECEIVED, REPORT_SENT, REPORT_BUSY };

typedef struct {
    u32 dma_length;
    u8 length, type, payload[58];
} Response;
STATIC_ASSERT(response_layout, sizeof(Response) == 64 && offsetof(Response, payload) == 6);

typedef struct {
    u8 initial[3], channel_stats, report_stats, packet_counts, test_enabled;
} ReceiverConfig;
STATIC_ASSERT(receiver_config_size, sizeof(ReceiverConfig) == 7);

extern ReceiverConfig receiver_config;
extern u32 last_id, slot;
extern u16 usb_count, events;
extern Response response _attribute_aligned_(4);
extern u8 phase, pairing, connected;
extern volatile u8 channel_index;
extern u16 hold_ticks;
extern u8 link_code, sequence, reply_size, reply_bytes[REPLY_CAPACITY];

void init_receiver(void);
void init_io_receiver(void);
void receiver_cycle(void);
void timer_tick(void);
void tick_link(void);
void tick_input(void);
void tx_done(void);
void rx_done(void);
int parse_frame(u8 *p);
int accept_pair(u8 *p);
void tune(s8 channel, u16 flags);
void listen(void);
void start_response(int length);
void restart_timer(u8 fast);
void update_channel(u8 *data, u8 n);
void expire_pairing(void);
void route_input(u8 *data, u8 n);
void stage_response(void);
void service_input(void);

/* Command slots stay live across transmissions until acknowledged or expired. */
enum { REPLY_NONE, REPLY_QUEUED, REPLY_TIMED, REPLY_SPECIAL, REPLY_SHORT };
enum { PENDING_SLOTS = 4, NO_SLOT = 255, RETRY_TIMEOUT_US = 30000, MAX_ATTEMPTS = 30 };
enum { RECEIVER_VERSION_LO = 0x85, RECEIVER_VERSION_HI = 0x04 };
typedef struct {
    u8 bytes[39], length;
    struct {
        u8 active, attempts, token;
        u32 start, deadline;
    } status;
} Pending;
STATIC_ASSERT(pending_stride, sizeof(Pending) == 51 && offsetof(Pending, status) == 40);
extern const u8 retry_limit[PENDING_SLOTS + 1], group_masks[DESKTOP_SLOTS];
extern u8 repeat_data[20];
extern u8 secondary[35] _attribute_aligned_(4);
extern Pending pending[PENDING_SLOTS] _attribute_aligned_(4);
extern volatile u8 next_kind, next_slot, next_token, next_ready;
extern volatile u8 sent_kind, sent_slot, sent_token, sent_sequence;
extern u8 slots[RX_SLOT_COUNT][RX_SLOT_BYTES];
extern u8 *volatile frame;
extern u8 pair_state, rssi, timed_out, received;
extern u8 usb_enabled, input_ready, ef_pending, ef_data[40];

/* Input reports and the desktop scheduler. */
typedef union {
    u8 raw[36];
    u8 xinput[XINPUT_SIZE];
    XReport pad;
} InputBuffer;
extern InputBuffer input_buffer _attribute_aligned_(4);
extern u8 mode_delay, idle_reports, dirty_groups, channel_samples;
extern u8 channel_report[32] _attribute_aligned_(4);
extern u16 repeat_count;
extern u8 version_pending, special_pending, special_length, special[40];
extern u16 rx_frames, rx_count, tx_count, links, fast_ticks, slow_ticks;
extern u16 report_delay;
typedef struct {
    u16 tx, rx;
} PacketStats;
extern PacketStats packet_stats _attribute_aligned_(4);
extern u32 channel_tick;
extern volatile int idle_time;
typedef struct {
    u8 phase, channel, power;
} TestMode;
extern TestMode test_mode;

/* Persistent receiver identity and radio settings. */
extern volatile u32 access_id;
extern u32 pair_id;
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
extern int (*pair_callback)(const u8 *);

/* Link, timing and report services. */
int check_id(const u8 *p);
void setup_radio(void), reset_channels(void), reset_motion(void), init_queues(void);
void tick_connected(void), commit_response(void), stage_input(void), schedule_response(void);
void prepare_reply(u8 *p, u8 n), tick_timeout(void), link_timeout(void);
void service_radio(void), service_repeat(void), service_motion(void), usb_changed(u8 status);
void count_report(u8 event);
void send_mode(u8 *p, u8 n);
void reset_stats(void);
const PacketStats *get_stats(void);
u8 get_rssi(void), channel_info(u8 item);
void short_reply(void);
void set_axes(u16 *src, s16 *dst, unsigned mode, unsigned step);
void fill_random(int n, u8 *dst);
u8 matched_groups(u8 mask, const Desktop *s, const FullInput *p);
void queue_output(u8 enabled);
u8 rumble(u8 left, u8 right, u8 c, u8 d, u8 e);
extern u8 output_length, output_data[40];
extern u16 timer_period, startup_delay;
extern u8 hop_channels[CHANNEL_COUNT] _attribute_aligned_(4);
extern volatile u8 hop_option;
extern u8 last_radio_report[REPORT_SIZE];
extern u8 host_length, reconnect_step, step;
extern u8 version_report[32] _attribute_aligned_(4);
extern u8 repeat_length, repeat_ticks, last_usb;

/* The motion cache stores Y before X for each stick. */
typedef union {
    struct {
        u16 ly, lx, ry, rx;
    };
    u16 values[4];
} StickState;
extern StickState previous_axes _attribute_aligned_(4), current_axes _attribute_aligned_(4);
extern u32 motion_time, first_motion, repeat_time_ms, desktop_tick, repeat_tick;
extern u32 last_tick, stats_time, pairing_time, report_time;
extern u16 timeouts, errors, disconnect_delay, report_count, sent_count, busy_count;
extern u8 link_phase, link_active, previous_usb;
extern u8 alternate, saw_data, saw_sync, last_rssi, confirmations;
extern u32 active_tx, peer, smooth_rssi, pair_start;
extern volatile u8 last_channel;
extern u8 last_request;
extern u16 fast_frames, normal_frames, sequence_errors, secondary_timer;
extern u8 last_raw[20], raw_length;
extern u8 last_gamepad[20] _attribute_aligned_(4);
extern volatile u8 staged_ready, staged, staged_kind, staged_slot, staged_token, staged_sequence;
#endif
