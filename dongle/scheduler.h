#ifndef F5_SCHEDULER_H
#define F5_SCHEDULER_H

#include "app.h"

/* A token distinguishes the current request from a previous occupant of a slot. */
typedef enum {
    REPLY_NONE, REPLY_QUEUED, REPLY_TIMED, REPLY_SPECIAL, REPLY_SHORT
} ReplyKind;
STATIC_ASSERT(reply_kind_size, sizeof(ReplyKind) == 1);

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
extern volatile ReplyKind next_kind, staged_kind, sent_kind;
extern volatile u8 next_command_slot, next_command_token, next_available;
extern volatile u8 stage_ready, staged, staged_command_slot;
extern volatile u8 staged_slot_token, stage_sequence;
extern volatile u8 sent_command_slot, sent_token, last_sent_sequence;

void init_queues(void);
void schedule_response(void);
void stage_response(void);
void commit_response(void);
void tick_timeout(void);
void link_timeout(void);

#endif
