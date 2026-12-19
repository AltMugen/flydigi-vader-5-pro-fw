#ifndef F5_TX_H
#define F5_TX_H
#include "driver.h"
#include "state.h"

typedef struct {
    Report report;
    volatile u8 pending;
} ReportCache;

extern volatile u8 uart_revision;
ReportCache *select_report(const Packet *staged, u8 last_ef);
void send_frame(const void *src);

static inline void reset_packet_counts(const u8 *cmd, ControllerCountState state)
{
    if (queue_command(&radio_command_queue, cmd, REPORT_SIZE)) {
        app_config.packet_counts = state;
        packet_counter.sent = 0;
        packet_counter.received = 0;
        sample_start = clock_time();
    }
}

#endif
