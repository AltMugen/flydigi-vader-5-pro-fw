#ifndef MAIN_TRANSPORT_H
#define MAIN_TRANSPORT_H

#include <stdint.h>

typedef struct {
    uint32_t received, accepted;
    uint32_t bad_checksum, bad_size, full, consumed;
    uint32_t queued, dropped, priority_queued, priority_dropped, sent;
    uint8_t rx_depth, tx_depth, priority_depth;
} TransportStats;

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
