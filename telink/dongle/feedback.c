/* Motor commands from the host and their periodic repeats. */
#include <string.h>
#include "driver.h"
#include "repeat_tick.h"
#include "status.h"
#include "output.h"
#include "feedback.h"
#include "scheduler.h"
#include "parse.h"
#include "test_mode.h"

enum { RUMBLE_BYTES = sizeof(RumbleCommand), RUMBLE_ONCE_A = 0xaa, RUMBLE_ONCE_B = 0xbb };

typedef union {
    u8 bytes[20];
    RumbleCommand rumble;
} RepeatBuffer;

static RepeatBuffer repeat_data;
static u8 repeat_length, rumble_counter;
u16 remaining_repeats;
static u32 repeat_tick;
static UsbStatus last_host_status;

void service_repeat(void)
{
    if (!repeat_tick_elapsed(&repeat_tick))
        return;
    u8 irq = irq_disable();
    if (remaining_repeats && ++rumble_counter >= REPEAT_TICKS) {
        /* Do not consume a finite stop repeat until it owns a queue slot.
         * Backpressure leaves the timer armed even if the empty check and
         * enqueue would otherwise disagree. */
        if (!queue_size(&radio_tx_queue) && queue_command(&radio_tx_queue, repeat_data.bytes,
                                                          repeat_length) == QUEUE_COMMAND_QUEUED) {
            rumble_counter = 0;
            if (remaining_repeats != REPEAT_CONTINUOUS)
                --remaining_repeats;
        } else
            rumble_counter = REPEAT_TICKS;
    }
    irq_restore(irq);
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
    return cmd->data[offsetof(Report, command)] == CMD_XINPUT_RUMBLE ? cmd : NULL;
}

/* Preserve order while dropping superseded motor commands. The caller
 * masks the radio ISR; read the original occupied span once, then publish
 * its new length. Each retained command is moved at most once. */
static inline void retain_output(Command *cmd, u8 read, u8 kept)
{
    if (read != kept)
        memcpy(queue_at(&radio_tx_queue, kept), cmd, sizeof *cmd);
}

static inline void finish_output(u8 count, u8 kept)
{
    if (kept < count)
        radio_tx_queue.in -= count - kept;
}

/* Replace the oldest queued motor command and drop any later stale stop or
 * motor repeats, so a new effect cancels an old pending stop. */
static int replace_queued_rumble(void)
{
    int replaced = 0, keep_reply = 0;
    u8 count = queue_size(&radio_tx_queue), kept = 0;
    for (u8 i = 0; i < count; ++i) {
        Command *cmd = queue_at(&radio_tx_queue, i);
        if (cmd->data[offsetof(Report, command)] == CMD_XINPUT_RUMBLE) {
            if (replaced)
                continue;
            if (cmd->length != output_frame_length ||
                memcmp(cmd->data, output_data.bytes, output_frame_length)) {
                if (!kept)
                    invalidate_queued_reply();
                cmd->repeats = COMMAND_REPEATS;
            } else if (!kept)
                keep_reply = 1;
            cmd->length = output_frame_length;
            memcpy(cmd->data, output_data.bytes, output_frame_length);
            replaced = 1;
        }
        retain_output(cmd, i, kept);
        ++kept;
    }
    finish_output(count, kept);
    /* The radio may still have the old BA prepared even after its
     * queue entry was retired. Keep only an unchanged head. */
    if (!keep_reply)
        discard_reply_command(CMD_XINPUT_RUMBLE);
    return replaced;
}

/* A V2 state supersedes every queued/periodic BA state, including a stop.
 * Removing a queued head must also prevent reuse of its prepared bytes. */
void cancel_legacy_rumble(void)
{
    remaining_repeats = rumble_counter = 0;
    u8 count = queue_size(&radio_tx_queue), kept = 0;
    for (u8 i = 0; i < count; ++i) {
        Command *cmd = queue_at(&radio_tx_queue, i);
        if (cmd->data[offsetof(Report, command)] == CMD_XINPUT_RUMBLE) {
            if (!i)
                invalidate_queued_reply();
            continue;
        }
        retain_output(cmd, i, kept);
        ++kept;
    }
    finish_output(count, kept);
    discard_reply_command(CMD_XINPUT_RUMBLE);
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

    /* ACK processing can advance the queue while USB replaces its entries. */
    u8 irq = irq_disable();
    int replaced = replace_queued_rumble();
    irq_restore(irq);
    return !replaced;
}

/* Return one when the caller must enqueue a separate command. */
u8 rumble(u8 left, u8 right, u8 extra0, u8 extra1, u8 extra2)
{
    RumbleCommand *cmd = &output_data.rumble;
    output_frame_length = RUMBLE_BYTES;
    cmd->sync[0] = SYNC_FIRST;
    cmd->sync[1] = SYNC_SECOND;
    cmd->command = CMD_XINPUT_RUMBLE;
    cmd->low_frequency = left;
    cmd->high_frequency = right;
    cmd->extra[0] = extra0;
    cmd->extra[1] = extra1;
    cmd->extra[2] = extra2;
    cmd->trailer[0] = 0;
    cmd->trailer[1] = 0;

    /* AA/AA and BB/BB bypass the repeat cache and queue replacement. */
    if (left == right && (left == RUMBLE_ONCE_A || left == RUMBLE_ONCE_B))
        return 1;
    return cache_rumble();
}

void usb_changed(UsbStatus status)
{
    /* A suspended or detached host cannot send its final zero report. */
    if (status != USB_ACTIVE)
        stop_v2_output();
    if (status != USB_ACTIVE && remaining_repeats &&
        (repeat_data.rumble.low_frequency || repeat_data.rumble.high_frequency))
        queue_output(rumble(0, 0, 0, 0, 0));
    if (last_host_status == USB_INITIAL && status == USB_ACTIVE) {
        RumbleCommand *initial = &repeat_data.rumble;
        repeat_length = RUMBLE_BYTES;
        initial->sync[0] = SYNC_FIRST;
        initial->sync[1] = SYNC_SECOND;
        initial->command = CMD_XINPUT_RUMBLE;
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

void reset_feedback(void)
{
    repeat_length = 0;
    rumble_counter = 0;
    remaining_repeats = 0;
    repeat_tick = 0;
}
