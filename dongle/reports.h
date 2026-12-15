#ifndef F5_REPORTS_H
#define F5_REPORTS_H

#include "app.h"
#include "diagnostics.h"

/* Input, desktop and diagnostic reports. */
typedef enum {
    USB_INITIAL, USB_ACTIVE, USB_POWER_DOWN_MDEV2, USB_DETACHED, USB_POWER_DOWN
} UsbStatus;
enum { REPORT_STATS_RUNNING = 2 };
typedef enum { REPORT_STATS_RESET, REPORT_RECEIVED, REPORT_SENT, REPORT_BUSY } ReportEvent;

typedef union {
    u8 raw[36];
    u8 xinput[XINPUT_SIZE];
    XReport pad;
} InputBuffer;
STATIC_ASSERT(input_buffer_size, sizeof(InputBuffer) == 36);

extern InputBuffer input_buffer;
extern UsbStatus usb_enabled, previous_usb, last_host_status;
extern u8 input_ready, ef_ready, ef_data[40];
extern u8 raw_cache[XINPUT_SIZE], raw_size;
extern u8 desktop_idle_frames, dirty_groups;
extern u16 secondary_delay, input_expiry_ticks;
extern u8 channel_samples, version_reply_needed;
extern DiagnosticReport channel_stats_report _attribute_aligned_(4);
extern VersionReply version_buffer _attribute_aligned_(4);
extern u16 report_count, sent_total, busy_count;
extern u32 desktop_timer_tick, channel_report_tick, report_time;

void check_usb(void);
void usb_changed(UsbStatus status);
void service_input(void);
void stage_input(void);
int report_changed(const u8 *report, u8 n);
void desktop_timer(void);
void tick_input(void);
void count_report(ReportEvent event);

/* The motion cache stores Y before X for each stick. */
typedef enum { MOTION_IDLE, MOTION_WAIT, MOTION_REPEAT } MotionState;

typedef union {
    struct {
        u16 ly, lx, ry, rx;
    };
    u16 values[4];
} StickState;
STATIC_ASSERT(stick_order, sizeof(StickState) == 8 && offsetof(StickState, lx) == 2 &&
                              offsetof(StickState, ry) == 4 && offsetof(StickState, rx) == 6);

extern StickState previous_axes _attribute_aligned_(4);
extern StickState stick_positions _attribute_aligned_(4);
extern MotionState motion_state;
extern u8 motion_step_count;
extern u32 motion_tick, motion_first_tick, motion_step_tick;

void reset_motion(void);
void service_motion(void);
void set_axes(const u16 src[4], s16 dst[4], unsigned mode, unsigned sample);

/* USB feedback and retransmission. */
typedef enum {
    RECONNECT_IDLE, RECONNECT_EXPECT_BA_AB, RECONNECT_EXPECT_AB_BA, RECONNECT_ARMED
} ReconnectState;
STATIC_ASSERT(report_states, sizeof(UsbStatus) == 1 && sizeof(MotionState) == 1 &&
                                 sizeof(ReconnectState) == 1 && sizeof(ReportEvent) == 1);

extern ReconnectState reconnect_state;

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
extern u8 usb_report_len;
extern RepeatBuffer repeat_data;
extern u8 repeat_length, rumble_counter;
extern u16 remaining_repeats;
extern u32 repeat_tick;

void report_mode(const ModeRequest *request, u8 n);
void queue_output(u8 enabled);
void handle_rumble(void);
u8 rumble(u8 left, u8 right, u8 extra0, u8 extra1, u8 extra2);
void service_repeat(void);
void reconnect(void);

#endif
