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
extern UsbStatus usb_enabled;
extern u8 input_ready, ef_ready, ef_data[40];
extern u8 raw_size;
extern u8 desktop_idle_frames, dirty_groups;
extern u16 input_expiry_ticks;
extern u8 channel_samples, version_reply_needed;
extern DiagnosticReport channel_stats_report;
extern u16 report_count, sent_total, busy_count;
extern u32 channel_report_tick, report_time;

void check_usb(void);
void usb_changed(UsbStatus status);
void service_input(void);
void stage_input(void);
int report_changed(const u8 *report, u8 n);
void desktop_timer(void);
void tick_input(void);
void count_report(ReportEvent event);

typedef enum { MOTION_IDLE, MOTION_WAIT, MOTION_REPEAT } MotionState;

extern MotionState motion_state;
extern u32 motion_first_tick;

void reset_motion(void);
void service_motion(void);

/* USB feedback and retransmission. */
typedef enum {
    RECONNECT_IDLE, RECONNECT_EXPECT_BA_AB, RECONNECT_EXPECT_AB_BA, RECONNECT_ARMED
} ReconnectState;
STATIC_ASSERT(report_states, sizeof(UsbStatus) == 1 && sizeof(MotionState) == 1 &&
                                 sizeof(ReconnectState) == 1 && sizeof(ReportEvent) == 1);

typedef struct {
    u8 sync[2], command, low_frequency, high_frequency;
    u8 extra[3], trailer[RF_TRAILER_SIZE];
} RumbleCommand;
STATIC_ASSERT(rumble_size, sizeof(RumbleCommand) == XINPUT_OUTPUT_SIZE + RF_TRAILER_SIZE);

typedef union {
    u8 bytes[40];
    RumbleCommand rumble;
} OutputBuffer;

extern OutputBuffer output_data, special_packet;
extern u8 output_frame_length, special_packet_ready, special_output_length;
extern u16 remaining_repeats;

void report_mode(const ModeRequest *request);
void queue_output(u8 enabled);
void handle_rumble(void);
u8 rumble(u8 left, u8 right, u8 extra0, u8 extra1, u8 extra2);
void service_repeat(void);
void reconnect(void);

#endif
