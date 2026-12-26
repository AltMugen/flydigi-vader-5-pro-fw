/* USB queues commands, the main loop selects a reply and the radio ISR
 * stages it for transmission. The next frame or timer tick commits it. */
#include <string.h>
#include "driver.h"
#include "parse.h"
#include "output.h"
#include "scheduler.h"

enum { PENDING_SLOTS = 4, NO_SLOT = 255, RETRY_TIMEOUT_US = 30000, MAX_ATTEMPTS = 30 };
enum { RESYNC_LIMIT = 5000 };

typedef struct {
    OutputBuffer data;
    u8 length, active, attempts, token;
    u32 start;
} Pending;

typedef enum { REPLY_NONE, REPLY_QUEUED, REPLY_TIMED, REPLY_VIBRATION, REPLY_SHORT } ReplyKind;

/* A USB request can reuse a slot while its previous occupant awaits an ACK. */
typedef struct {
    ReplyKind kind;
    u8 slot, token, sequence;
} Reply;

static Command radio_tx_pool[COMMAND_SLOTS], usb_reply_pool[COMMAND_SLOTS];
Queue radio_tx_queue = QUEUE_INIT(radio_tx_pool);
Queue usb_reply_queue = QUEUE_INIT(usb_reply_pool);
static Pending pending[PENDING_SLOTS];
static volatile Reply next_reply = {.slot = NO_SLOT};
static volatile Reply staged_reply = {.slot = NO_SLOT};
static volatile Reply sent_reply = {.slot = NO_SLOT};
static u16 seq_error_streak;
static u8 v2_queue_turn;
u8 sequence;

void init_queues(void)
{
    queue_reset(&radio_tx_queue);
    queue_reset(&usb_reply_queue);
    memset(pending, 0, sizeof pending);
    next_reply = (Reply){.slot = NO_SLOT};
    staged_reply = (Reply){.slot = NO_SLOT};
    sent_reply = (Reply){.slot = NO_SLOT};
    seq_error_streak = 0;
    v2_queue_turn = 0;
    sequence = 0;
}

/* Called with interrupts disabled. An ACK for the previous payload must
 * never retire the command which just took its place at the queue head. */
void invalidate_queued_reply(void)
{
    if (next_reply.kind == REPLY_QUEUED)
        next_reply.kind = REPLY_NONE;
    if (staged_reply.kind == REPLY_QUEUED)
        staged_reply.kind = REPLY_NONE;
    if (sent_reply.kind == REPLY_QUEUED)
        sent_reply.kind = REPLY_NONE;
}

/* USB replaced/cancelled a motor state. Retire both its accounting and the
 * prepared bytes; ACK metadata alone does not describe the latter. */
void invalidate_vibration_reply(void)
{
    if (next_reply.kind == REPLY_VIBRATION)
        next_reply.kind = REPLY_NONE;
    if (staged_reply.kind == REPLY_VIBRATION)
        staged_reply.kind = REPLY_NONE;
    if (sent_reply.kind == REPLY_VIBRATION)
        sent_reply.kind = REPLY_NONE;
    discard_reply_command(CMD_VIBRATION);
}

static void expire_pending(void)
{
    for (int i = 0; i < PENDING_SLOTS; ++i)
        if (pending[i].active && clock_time_exceed(pending[i].start, RETRY_TIMEOUT_US))
            pending[i].active = 0;
}

static Pending *available_slot(void)
{
    Pending *oldest = &pending[0];
    u32 now = clock_time();
    for (int i = 0; i < PENDING_SLOTS; ++i) {
        Pending *item = &pending[i];
        if (!item->active)
            return item;
        if (now - item->start > now - oldest->start)
            oldest = item;
    }
    return oldest;
}

void save_pending(const u8 *data, u8 length)
{
    if (length > MAX_OUTPUT_LENGTH)
        return;
    expire_pending();
    Pending *item = available_slot();
    item->active = 0;
    ++item->token;
    item->attempts = 0;
    item->start = clock_time();
    item->length = length;
    memcpy(item->data.bytes, data, length);
    item->active = 1;
}

static u8 select_pending_slot(void)
{
    /* The retry budget depends on occupancy. A request over the current
     * budget may become eligible again when another slot is released. */
    static const u8 retry_limit[PENDING_SLOTS + 1] = {0, MAX_ATTEMPTS, 15, 7, 4};
    expire_pending();
    unsigned count = 0;
    for (int i = 0; i < PENDING_SLOTS; ++i) {
        if (pending[i].attempts >= MAX_ATTEMPTS)
            pending[i].active = 0;
        if (pending[i].active)
            ++count;
    }

    u8 best = NO_SLOT;
    u32 now = clock_time();
    for (u8 i = 0; i < PENDING_SLOTS; ++i) {
        const Pending *item = &pending[i];
        if (!item->active || item->attempts >= retry_limit[count])
            continue;
        if (best == NO_SLOT || item->attempts < pending[best].attempts ||
            (item->attempts == pending[best].attempts &&
             now - item->start > now - pending[best].start))
            best = i;
    }
    return best;
}

static void select_response(ReplyKind kind)
{
    /* Leave a timed or V2 reply identifiable until its ACK is processed.
     * A V2 ACK must not retire an ordinary command which has not been sent. */
    if (sent_reply.kind == REPLY_TIMED || (sent_reply.kind == REPLY_VIBRATION && vibration_v2))
        next_reply = (Reply){.kind = kind, .slot = NO_SLOT};
    else {
        next_reply = (Reply){.kind = REPLY_NONE, .slot = NO_SLOT};
        sent_reply = (Reply){.kind = kind, .slot = NO_SLOT, .sequence = sequence};
    }
}

void schedule_response(void)
{
    u8 slot = select_pending_slot();
    /* The radio interrupt sends the reply bytes and records which reply they
     * are. Keep it out until both describe the same reply. */
    u8 irq = irq_disable();
    Command *cmd = queue_front(&radio_tx_queue);
    if (vibration_v2 && vibration_ready && clock_time_exceed(vibration_started, V2_WINDOW_US)) {
        vibration_ready = 0;
        invalidate_vibration_reply();
    }
    if (slot != NO_SLOT) {
        Pending *item = &pending[slot];
        next_reply = (Reply){.kind = REPLY_TIMED, .slot = slot, .token = item->token};
        prepare_reply(item->data.bytes, item->length);
    } else if (vibration_v2 && vibration_ready && (!cmd || !v2_queue_turn)) {
        /* Continuous V2 replacements must not starve ordinary commands, nor
         * can an ordinary command suppress a pending stop indefinitely. */
        v2_queue_turn = cmd != NULL;
        next_reply =
            (Reply){.kind = REPLY_VIBRATION, .slot = NO_SLOT, .token = vibration_generation};
        prepare_reply(vibration_packet.bytes, vibration_length);
    } else if (cmd) {
        v2_queue_turn = 0;
        select_response(REPLY_QUEUED);
        prepare_reply(cmd->data, cmd->length);
    } else if (vibration_ready) {
        select_response(REPLY_VIBRATION);
        prepare_reply(vibration_packet.bytes, vibration_length);
        vibration_ready = 0;
    } else {
        select_response(REPLY_SHORT);
        short_reply();
    }
    irq_restore(irq);
}

_attribute_ram_code_sec_ void stage_response(void)
{
    Reply reply = next_reply;
    /* A V2 reply is a counted transmission even if an older timed reply
     * has not been acknowledged. Keep that timed slot pending (do not
     * credit it with delivery) when the actual next transmission is V2. */
    bool counted = reply.kind == REPLY_TIMED || (reply.kind == REPLY_VIBRATION && vibration_v2);
    if (reply.kind == REPLY_NONE || (!counted && sent_reply.kind == REPLY_TIMED))
        return;
    reply.sequence = sequence;
    staged_reply = reply;
}

static int matches_pending(Reply reply)
{
    return reply.slot < PENDING_SLOTS && pending[reply.slot].active &&
           pending[reply.slot].token == reply.token;
}

_attribute_ram_code_sec_ void commit_response(void)
{
    Reply reply = staged_reply;
    if (reply.kind == REPLY_NONE)
        return;
    staged_reply = (Reply){.kind = REPLY_NONE, .slot = NO_SLOT};
    if (reply.kind == REPLY_TIMED) {
        if (matches_pending(reply))
            ++pending[reply.slot].attempts;
        else {
            reply.kind = REPLY_NONE;
            reply.slot = NO_SLOT;
        }
    } else if (reply.kind == REPLY_VIBRATION && vibration_v2) {
        if (vibration_ready && reply.token == vibration_generation) {
            --vibration_ready;
            if (!vibration_ready) {
                /* Prevent a fourth send before the next scheduler pass. */
                if (next_reply.kind == REPLY_VIBRATION && next_reply.token == reply.token) {
                    next_reply = (Reply){.kind = REPLY_NONE, .slot = NO_SLOT};
                    short_reply();
                }
            }
        }
    } else
        next_reply = (Reply){.kind = REPLY_NONE, .slot = NO_SLOT};
    sent_reply = reply;
}

_attribute_ram_code_sec_ void acknowledge_response(u8 seq)
{
    Reply sent = sent_reply;
    if (seq != sequence) {
        if (++seq_error_streak < RESYNC_LIMIT)
            return;
        seq_error_streak = 0;
        sequence = seq;
        if (sent.kind == REPLY_QUEUED && queue_size(&radio_tx_queue))
            queue_pop(&radio_tx_queue);
    } else {
        seq_error_streak = 0;
        ++sequence;
        if (sent.kind == REPLY_QUEUED) {
            Command *cmd = queue_front(&radio_tx_queue);
            if (cmd && cmd->repeats) {
                if (--cmd->repeats) {
                    sent_reply.sequence = sequence;
                    return;
                }
                queue_pop(&radio_tx_queue);
            }
        } else if (sent.kind == REPLY_TIMED) {
            if (matches_pending(sent))
                pending[sent.slot].active = 0;
            if (next_reply.kind == REPLY_TIMED && sent.slot == next_reply.slot &&
                sent.token == next_reply.token) {
                next_reply = (Reply){.kind = REPLY_SHORT, .slot = NO_SLOT};
                short_reply();
            }
        }
    }
    sent_reply = (Reply){.kind = REPLY_NONE, .slot = NO_SLOT};
}
