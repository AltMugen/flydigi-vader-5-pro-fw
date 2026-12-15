#ifndef F5_SCHEDULER_H
#define F5_SCHEDULER_H

#include "app.h"
#include "diagnostics.h"

/* A token distinguishes the current request from a previous occupant of a slot. */
enum { REPLY_NONE, REPLY_QUEUED, REPLY_TIMED, REPLY_SPECIAL, REPLY_SHORT };
enum { PENDING_SLOTS = 4, NO_SLOT = 255, RETRY_TIMEOUT_US = 30000, MAX_ATTEMPTS = 30 };
enum { MAX_OUTPUT_LENGTH = 39 };

typedef struct {
    u8 bytes[MAX_OUTPUT_LENGTH], length;
    struct {
        u8 active, attempts, token;
        u32 start, deadline;
    } status;
} Pending;
/* Only the base of pending[] is word-aligned. The timestamps can be unaligned. */
STATIC_ASSERT(pending_layout, sizeof(Pending) == 51 && offsetof(Pending, status) == 40 &&
                                  offsetof(Pending, status.start) == 43 &&
                                  offsetof(Pending, status.deadline) == 47);

extern Queue radio_tx_queue, usb_reply_queue;
extern const u8 retry_limit[PENDING_SLOTS + 1];
extern Pending pending[PENDING_SLOTS] _attribute_aligned_(4);
extern u16 seq_error_streak;

/* The main loop selects the next reply. The radio ISR stages it for TX.
 * Committing it advances the attempt count and identifies the expected ACK. */
extern volatile u8 next_kind, next_command_slot, next_command_token, next_available;
extern volatile u8 stage_ready, staged, staged_kind, staged_command_slot;
extern volatile u8 staged_slot_token, stage_sequence;
extern volatile u8 sent_kind, sent_command_slot, sent_token, last_sent_sequence;

void init_queues(void);
void schedule_response(void);
void stage_response(void);
void commit_response(void);
void tick_timeout(void);
void link_timeout(void);

/* Input, desktop and diagnostic reports. */
enum { USB_ACTIVE = 1, USB_POWER_DOWN_MDEV2, USB_DETACHED, USB_POWER_DOWN };
enum { REPORT_STATS_RUNNING = 2 };
enum { REPORT_STATS_RESET, REPORT_RECEIVED, REPORT_SENT, REPORT_BUSY };

typedef union {
    u8 raw[36];
    u8 xinput[XINPUT_SIZE];
    XReport pad;
} InputBuffer;

extern InputBuffer input_buffer _attribute_aligned_(4);
extern u8 usb_enabled, previous_usb, input_ready, ef_ready, ef_data[40];
extern u8 raw_cache[XINPUT_SIZE], raw_size;
extern u8 last_gamepad[XINPUT_SIZE] _attribute_aligned_(4);
extern u8 desktop_idle_frames, dirty_groups;
extern u16 secondary_delay, input_expiry_ticks;
extern u8 channel_samples, version_reply_needed;
extern DiagnosticReport channel_stats_report _attribute_aligned_(4);
extern VersionReply version_buffer _attribute_aligned_(4);
extern u16 report_count, sent_total, busy_count;
extern u32 desktop_timer_tick, channel_report_tick, report_time;

void check_usb(void);
void usb_changed(u8 status);
void service_input(void);
void stage_input(void);
void tick_input(void);
void count_report(u8 event);

/* The motion cache stores Y before X for each stick. */
enum { MOTION_IDLE, MOTION_WAIT, MOTION_REPEAT };

typedef union {
    struct {
        u16 ly, lx, ry, rx;
    };
    u16 values[4];
} StickState;

extern StickState previous_axes _attribute_aligned_(4);
extern StickState stick_positions _attribute_aligned_(4);
extern u8 motion_state, motion_step_count;
extern u32 motion_tick, motion_first_tick, motion_step_tick;

void reset_motion(void);
void service_motion(void);
void set_axes(u16 *src, s16 *dst, unsigned mode, unsigned sample);

/* USB feedback and retransmission. */
typedef struct {
    u8 sync[2], command, low_frequency, high_frequency;
    u8 extra[3], trailer[RF_TRAILER_SIZE];
} RumbleCommand;
STATIC_ASSERT(rumble_size, sizeof(RumbleCommand) == XINPUT_OUTPUT_SIZE + RF_TRAILER_SIZE);

typedef union {
    u8 bytes[40];
    RumbleCommand rumble;
} OutputBuffer;

typedef union {
    u8 bytes[20];
    RumbleCommand rumble;
} RepeatBuffer;

extern OutputBuffer output_data, special_packet;
extern u8 output_frame_length, special_packet_ready, special_output_length;
extern u8 usb_report_len, reconnect_state, last_host_status;
extern RepeatBuffer repeat_data;
extern u8 repeat_length, rumble_counter;
extern u16 remaining_repeats;
extern u32 repeat_tick;

void queue_output(u8 enabled);
void handle_rumble(void);
u8 rumble(u8 left, u8 right, u8 extra0, u8 extra1, u8 extra2);
void service_repeat(void);
void reconnect(void);

#endif
