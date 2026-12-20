#ifndef MAIN_TRANSPORT_H
#define MAIN_TRANSPORT_H

#include <stdint.h>

typedef struct {
    uint32_t received, accepted;
    uint32_t bad_checksum, bad_size, full, consumed;
    uint32_t queued, dropped, priority_queued, priority_dropped, sent;
    uint8_t rx_depth, tx_depth, priority_depth;
} TransportStats;

uint8_t post_frame(uint8_t priority, const uint8_t *frame, uint8_t allow_pending);
int peek_frame(uint8_t *frame);
int poll_frame(uint8_t *out);
int send_depth(uint8_t priority);
int send_capacity(uint8_t priority);

void route_wired(void);
void route_wireless(void);
void reports_update(void);

void receive_frame(const uint8_t *bytes, uint32_t size);
void queue_frame(const uint8_t *frame, int allow_pending);
void queue_priority(const uint8_t *frame);
void send_next_frame(void);
void transport_init(void);
void transport_stats(TransportStats *out);

#endif
