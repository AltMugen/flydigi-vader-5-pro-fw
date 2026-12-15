/* Stage the selected reply just before TX. Commit it before parsing the
 * next data frame or on a connected timer tick, even if no ACK arrived. */
#include "receiver.h"
#include "scheduler.h"
#include "reports.h"

u8 axis_filter_mode = 2;
volatile u8 staged_command_slot = NO_SLOT;
OutputBuffer special_packet = {{0}};

/* EF is forwarded to EP3 independently of queued commands. */
u8 ef_data[40];
u8 reserved_after_ef[4];

/* Indexed by the number of outstanding timed commands. */
const u8 retry_limit[PENDING_SLOTS + 1] = {0, MAX_ATTEMPTS, 15, 7, 4};

_attribute_ram_code_sec_ void stage_response(void)
{
    if (next_kind && (next_kind == REPLY_TIMED || (next_available && sent_kind != REPLY_TIMED))) {
        staged_kind = next_kind;
        stage_sequence = sequence;
        staged_command_slot = next_command_slot;
        staged_slot_token = next_command_token;
        stage_ready = next_available;
        staged = 1;
    }
}

_attribute_ram_code_sec_ void commit_response(void)
{
    if (!staged)
        return;
    sent_kind = staged_kind;
    last_sent_sequence = stage_sequence;
    sent_command_slot = staged_command_slot;
    sent_token = staged_slot_token;
    staged = 0;
    if (sent_kind == REPLY_TIMED) {
        if (sent_command_slot < PENDING_SLOTS && pending[sent_command_slot].status.active &&
            pending[sent_command_slot].status.token == sent_token) {
            ++pending[sent_command_slot].status.attempts;
            /* The interrupt path reads the volatile slot again after the increment. */
            (void)sent_command_slot;
        } else {
            sent_kind = REPLY_NONE;
            sent_command_slot = NO_SLOT;
        }
    } else if (stage_ready) {
        next_kind = REPLY_NONE;
        next_command_slot = NO_SLOT;
        next_command_token = 0;
        next_available = 0;
    }
    staged_kind = REPLY_NONE;
    staged_command_slot = NO_SLOT;
    staged_slot_token = 0;
    stage_ready = 0;
}
