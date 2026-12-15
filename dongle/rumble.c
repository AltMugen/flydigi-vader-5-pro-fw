#include <string.h>
#include "feedback.h"
#include "receiver.h"
#include "reports.h"
#include "scheduler.h"
#include "test_mode.h"

/* Host feedback and radio test mode. */
enum { RUMBLE_BYTES = sizeof(RumbleCommand), RUMBLE_ONCE_A = 0xaa, RUMBLE_ONCE_B = 0xbb };

void service_repeat(void)
{
    if (!repeat_tick_elapsed(&repeat_tick))
        return;
    if (!remaining_repeats || ++rumble_counter < REPEAT_TICKS)
        return;
    rumble_counter = 0;
    /* Finite repeats are consumed even when the queue is busy. */
    if (remaining_repeats != REPEAT_CONTINUOUS)
        --remaining_repeats;
    if (!queue_size(&radio_tx_queue))
        queue_command(&radio_tx_queue, repeat_data.bytes, repeat_length);
}

void queue_output(u8 enabled)
{
    if (enabled)
        queue_command(&radio_tx_queue, output_data.bytes, output_frame_length);
}

/* The caller has checked that the queue is nonempty. Only a motor
 * command at the front may be replaced in place. */
static inline Command *front_output(void)
{
    Command *cmd = queue_front(&radio_tx_queue);
    return cmd->data[offsetof(Report, command)] == CMD_OUTPUT ? cmd : NULL;
}

static inline u8 cache_rumble(void)
{
    const RumbleCommand *cmd = &output_data.rumble;
    if (!cmd->low_frequency && !cmd->high_frequency)
        remaining_repeats = STOP_REPEATS;
    else
        remaining_repeats = REPEAT_CONTINUOUS;
    repeat_length = RUMBLE_BYTES;
    memcpy(repeat_data.bytes, output_data.bytes, RUMBLE_BYTES);

    if (!queue_size(&radio_tx_queue))
        return 1;
    Command *first = front_output();
    if (!first)
        return 1;
    memcpy(first->data, output_data.bytes, output_frame_length);
    return 0;
}

/* Return one when the caller must enqueue a separate command. */
u8 rumble(u8 left, u8 right, u8 extra0, u8 extra1, u8 extra2)
{
    RumbleCommand *cmd = &output_data.rumble;
    output_frame_length = RUMBLE_BYTES;
    cmd->sync[0] = SYNC_FIRST;
    cmd->sync[1] = SYNC_SECOND;
    cmd->command = CMD_OUTPUT;
    cmd->low_frequency = left;
    cmd->high_frequency = right;
    cmd->extra[0] = extra0;
    cmd->extra[1] = extra1;
    cmd->extra[2] = extra2;
    cmd->trailer[0] = 0;
    cmd->trailer[1] = 0;

    /* AA/AA and BB/BB bypass both the repeat cache and queue replacement.
     * Keeping default first preserves TC32's branch order in the factory image. */
    switch (cmd->low_frequency) {
        default:
            if (cmd->high_frequency != RUMBLE_ONCE_B || cmd->low_frequency != RUMBLE_ONCE_B)
                break;
            return 1;
        case RUMBLE_ONCE_A:
            if (cmd->high_frequency != RUMBLE_ONCE_A)
                break;
            return 1;
    }
    return cache_rumble();
}

void report_mode(const ModeRequest *request, u8 n)
{
    (void)n;
    reply_test_mode(request);
}

void usb_changed(UsbStatus status)
{
    if (last_host_status == USB_INITIAL && status == USB_ACTIVE) {
        RumbleCommand *initial = &repeat_data.rumble;
        repeat_length = RUMBLE_BYTES;
        initial->sync[0] = SYNC_FIRST;
        initial->sync[1] = SYNC_SECOND;
        initial->command = CMD_OUTPUT;
        initial->low_frequency = 0x30;
        initial->high_frequency = 0x30;
        const size_t offset = offsetof(RumbleCommand, extra);
        memset(repeat_data.bytes + offset, 0, sizeof *initial - offset);
        remaining_repeats = 254;
        if (queue_size(&radio_tx_queue)) {
            Command *cmd = front_output();
            if (cmd) {
                memcpy(cmd->data, repeat_data.bytes, repeat_length);
                initial->low_frequency = 0;
                initial->high_frequency = 0;
                return;
            }
        }
    }
    last_host_status = status;
}
