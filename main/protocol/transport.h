#ifndef MAIN_TRANSPORT_H
#define MAIN_TRANSPORT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t received, accepted;
    uint32_t bad_checksum, bad_size, full, consumed;
    uint32_t queued, dropped, priority_queued, priority_dropped, sent;
    uint8_t rx_depth, tx_depth, priority_depth;
} TransportStats;

/* What a received frame is, by its sync bytes and command byte. */
typedef enum {
    FRAME_UNFRAMED,  /* no sync bytes; handed to the command table as it is */
    FRAME_COMPANION, /* CMD_INPUT from the radio chip, answered in poll_frame() */
    FRAME_DINPUT,    /* CMD_DINPUT, dropped in poll_frame() */
    FRAME_RUMBLE,    /* CMD_XINPUT_RUMBLE, applied without a reply */
    FRAME_IGNORED,   /* CMD_IGNORED, dropped without a reply */
    FRAME_COMMAND    /* a request that gets a reply */
} FrameKind;

FrameKind classify_frame(const uint8_t *frame);
/* Three ways to queue a frame for the radio chip. A reply waits behind the
 * frames that are queued already. A report is the newest state and is dropped
 * when anything is queued before it. A priority frame goes into the queue that
 * is emptied first. Each is dropped when its queue is full. */
void send_reply(const uint8_t *frame);
void send_report(const uint8_t *frame);
void send_priority(const uint8_t *frame);
bool peek_frame(uint8_t *frame);
bool poll_frame(uint8_t *out);
/* The frames waiting in the priority queue or in the ordinary one, and the
 * room left there. */
int send_depth(bool priority);
int send_capacity(bool priority);

void route_wired(void);
void route_wireless(void);
void transport_update(void);

void receive_frame(const uint8_t *bytes, uint32_t size);
void transport_init(void);
void transport_stats(TransportStats *out);

#endif
