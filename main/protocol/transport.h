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
void start_companion_pairing(void);
void set_companion_resolution(void);
int peek_frame(uint8_t *out);
int poll_frame(uint8_t *out);
int send_depth(uint8_t priority);
int send_capacity(uint8_t priority);
void link_stats(TransportStats *stats);

void reports_init(void);
void report_start(void);
void report_stop(void);
void route_wired(void);
void route_wireless(void);
void reports_update(uint16_t elapsed);

void receive_frame(const uint8_t *bytes, uint32_t size);
int read_frame(uint8_t *frame);
int take_link_event(uint8_t *event);
void discard_frame(void);
void queue_frame(const uint8_t *frame, int allow_pending);
int tx_depth(void);
void queue_priority(const uint8_t *frame);
int priority_depth(void);
void send_next_frame(void);
void transport_init(void);
void transport_stats(TransportStats *stats);

#endif
