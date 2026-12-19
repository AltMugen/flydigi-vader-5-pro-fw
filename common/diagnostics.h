#ifndef F5_DIAGNOSTICS_H
#define F5_DIAGNOSTICS_H
#include "protocol.h"

/* F8 through FB share a five-byte prefix. The two-byte counters start
 * at odd offsets, with the low byte first. */
typedef struct {
    u8 low, high;
} CounterBytes;

static inline CounterBytes counter_bytes(u16 value)
{
    return (CounterBytes){value, value >> 8};
}

typedef struct {
    u8 channel, rssi;
} ChannelSample;

enum { DIAG_START = 1, DIAG_STOP = 2, DIAG_RESET = 3 };
enum { DIAG_SAMPLE = 1, DIAG_CONTROL = 6 };
#define PACKET_COUNT_RESET {SYNC_FIRST, SYNC_SECOND, CMD_PACKET_COUNTS, DIAG_CONTROL, DIAG_RESET}

typedef union {
    u8 bytes[REPORT_SIZE];
    struct {
        u8 sync[2], command, type, operation;
        union {
            struct {
                CounterBytes timeouts;
                u8 misses[CHANNEL_COUNT], suffix;
            } link;
            ChannelSample samples[CHANNEL_COUNT];
            struct {
                u8 prefix[2];
                CounterBytes received, sent, busy;
            } usb;
            /* The controller starts the FB report. The receiver fills
             * in the other two fields before forwarding it over USB. */
            struct {
                CounterBytes controller_tx, receiver_rx, controller_rx, receiver_tx;
            } packets;
        };
    };
} DiagnosticReport;
STATIC_ASSERT(diagnostic_size, sizeof(DiagnosticReport) == REPORT_SIZE);
STATIC_ASSERT(channel_layout, offsetof(DiagnosticReport, link.misses) == 7 &&
                                  offsetof(DiagnosticReport, samples) == 5 &&
                                  sizeof(ChannelSample) == 2);
STATIC_ASSERT(usb_counters, offsetof(DiagnosticReport, usb.received) == 7 &&
                                offsetof(DiagnosticReport, usb.busy) == 11);
STATIC_ASSERT(packet_counters, offsetof(DiagnosticReport, packets.controller_tx) == 5 &&
                                   offsetof(DiagnosticReport, packets.receiver_rx) == 7 &&
                                   offsetof(DiagnosticReport, packets.controller_rx) == 9 &&
                                   offsetof(DiagnosticReport, packets.receiver_tx) == 11);

#endif
