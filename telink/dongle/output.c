/* Reports from the USB host on their way to the controller. */
#include <string.h>
#include "timer.h"
#include "irq.h"
#include "gpio.h"
#include "settings.h"
#include "parse.h"
#include "route.h"
#include "input.h"
#include "output.h"
#include "feedback.h"
#include "scheduler.h"
#include "test_mode.h"

/* Motor values that spell the host's reconnect request. */
enum { RECONNECT_KEY_A = 0xab, RECONNECT_KEY_B = 0xba, RECONNECT_OFF_US = 100 * 1000 };

typedef enum {
    RECONNECT_IDLE,
    RECONNECT_EXPECT_BA_AB,
    RECONNECT_EXPECT_AB_BA,
    RECONNECT_ARMED
} ReconnectState;

static ReconnectState reconnect_state;
OutputBuffer output_data, vibration_packet;
u8 output_frame_length, vibration_length;
/* The radio ISR retires sends; USB/scheduler replace state with IRQs masked. */
volatile u8 vibration_ready, vibration_v2, vibration_generation;
u32 vibration_started;

/* Select the USB OUT format after inspecting the two prefix bytes. */
typedef union {
    u8 bytes[36];
    XOutput motors;
    ModeRequest mode;
    DiagnosticReport diagnostic;
    Report report;
} HostFrame;
STATIC_ASSERT(host_frame_size, sizeof(HostFrame) == 36);
enum { MIN_HOST_FRAME = offsetof(Report, command) + 1 };
static HostFrame host_frame;

void reset_output(void)
{
    cancel_v2_output();
    output_frame_length = 0;
    vibration_ready = 0;
    vibration_length = 0;
    vibration_v2 = 0;
    ++vibration_generation;
    reconnect_state = RECONNECT_IDLE;
}

void cancel_v2_output(void)
{
    u8 irq = irq_disable();
    if (vibration_v2) {
        vibration_ready = vibration_v2 = 0;
        ++vibration_generation;
        invalidate_vibration_reply();
    }
    irq_restore(irq);
}

void stop_v2_output(void)
{
    u8 irq = irq_disable();
    if (vibration_v2 && vibration_nonzero(vibration_packet.vibration.levels)) {
        invalidate_vibration_reply();
        vibration_packet.vibration.levels = (VibrationLevels){0, 0, 0, 0};
        ++vibration_generation;
        vibration_started = clock_time();
        vibration_ready = V2_SENDS;
    }
    irq_restore(irq);
}

static void reconnect(void)
{
    usb_dp_pullup_en(0);
    sleep_us(RECONNECT_OFF_US);
    usb_dp_pullup_en(1);
}

static void handle_rumble(void)
{
    const XOutput *motors = &host_frame.motors;
    u8 result = 0;
    if (!motors->id && motors->length == XINPUT_OUTPUT_SIZE) {
        /* A B, B A, A B arm a reconnect on the next XInput report. */
        if (reconnect_state == RECONNECT_IDLE) {
            if (motors->low_frequency == RECONNECT_KEY_A &&
                motors->high_frequency == RECONNECT_KEY_B) {
                reconnect_state = RECONNECT_EXPECT_BA_AB;
                return;
            }
        } else if (reconnect_state == RECONNECT_EXPECT_BA_AB) {
            if (motors->low_frequency == RECONNECT_KEY_B &&
                motors->high_frequency == RECONNECT_KEY_A) {
                reconnect_state = RECONNECT_EXPECT_AB_BA;
                return;
            }
            reconnect_state = RECONNECT_IDLE;
        } else if (reconnect_state == RECONNECT_EXPECT_AB_BA) {
            if (motors->low_frequency == RECONNECT_KEY_A &&
                motors->high_frequency == RECONNECT_KEY_B) {
                reconnect_state = RECONNECT_ARMED;
                return;
            }
            reconnect_state = RECONNECT_IDLE;
        } else if (reconnect_state == RECONNECT_ARMED) {
            reconnect_state = RECONNECT_IDLE;
            reconnect();
            return;
        }
        cancel_v2_output();
        result = rumble(motors->low_frequency, motors->high_frequency, 0, 0, 0);
    }
    queue_output(result);
}

void handle_output(const u8 *src, u32 len)
{
    /* The shortest report holds the two prefix bytes and a command. Clear the
     * rest so that a short report is not completed by the one before it. */
    if (len < MIN_HOST_FRAME || len > sizeof host_frame)
        return;
    u8 n = len;
    memcpy(host_frame.bytes, src, n);
    memset(host_frame.bytes + n, 0, sizeof host_frame - n);
    if (host_frame.bytes[0] == SYNC_FIRST && host_frame.bytes[1] == SYNC_SECOND) {
        u8 cmd = host_frame.report.command;
        if (cmd == CMD_CHANNEL_REPORT) {
            if (host_frame.diagnostic.operation == DIAG_START) {
                memset(channel_stats_report.bytes, 0, sizeof channel_stats_report);
                channel_samples = 0;
                channel_report_tick = clock_time();
                receiver_config.channel_stats = 1;
            } else if (host_frame.diagnostic.operation == DIAG_STOP) {
                memset(channel_stats_report.bytes, 0, sizeof channel_stats_report);
                channel_samples = 0;
                channel_report_tick = 0;
                receiver_config.channel_stats = 0;
            }
        } else if (cmd == CMD_MODE)
            reply_test_mode(&host_frame.mode);
        else if (cmd == CMD_VERSION)
            version_reply_needed = 1;
        else {
            if (cmd == CMD_PACKET_COUNTS) {
                if (host_frame.diagnostic.operation == DIAG_STOP)
                    receiver_config.packet_counts = PACKET_COUNTS_OFF;
            }
            memcpy(output_data.bytes, host_frame.bytes, n);
            memset(output_data.bytes + n, 0, RF_TRAILER_SIZE);
            output_frame_length = n + RF_TRAILER_SIZE;
            if (cmd == CMD_VIBRATION) {
                const VibrationRequest *request = &host_frame.report.vibration;
                if (claims_v2(request, n) && !is_v2(request, n))
                    return; /* Never zero-pad a truncated claimed V2. */
                if (output_frame_length <= MAX_OUTPUT_LENGTH) {
                    u8 irq = irq_disable();
                    int v2 = is_v2(request, n);
                    if (v2 || vibration_v2)
                        invalidate_vibration_reply();
                    if (v2)
                        cancel_legacy_rumble();
                    memcpy(vibration_packet.bytes, output_data.bytes, output_frame_length);
                    vibration_length = output_frame_length;
                    ++vibration_generation;
                    vibration_v2 = v2;
                    vibration_started = clock_time();
                    vibration_ready = v2 ? V2_SENDS : 1;
                    irq_restore(irq);
                }
            } else if (cmd == CMD_HAPTIC_STREAM) {
                save_pending(output_data.bytes, output_frame_length);
            } else
                queue_output(1);
        }
    } else if (!host_frame.bytes[0] && host_frame.bytes[1] == XINPUT_OUTPUT_SIZE)
        handle_rumble();
}
