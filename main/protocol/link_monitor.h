#ifndef MAIN_LINK_MONITOR_H
#define MAIN_LINK_MONITOR_H

#include <stdint.h>

/* Whose frames are counted: the exchange with the display board alone.
 * Nothing in this firmware feeds the other two channels; the host reads
 * MONITOR_SPARE in the runtime snapshot. */
typedef enum { MONITOR_DISPLAY = 0, MONITOR_SPARE = 2, MONITOR_CHANNELS } MonitorChannel;

/* What monitor_mode() takes. Every mode clears the counters first. The two
 * periodic modes count as MONITOR_COUNTING does and set
 * MONITOR_FLAG_PERIODIC in the report. */
typedef enum {
    MONITOR_OFF,
    MONITOR_COUNTING,
    MONITOR_PERIODIC_1S,
    MONITOR_PERIODIC_100MS
} MonitorMode;

/* What monitor_error() counts. This firmware reports only
 * MONITOR_ERROR_EXCHANGE. What the factory image meant by the other three
 * codes is not known. */
typedef enum {
    MONITOR_ERROR_1 = 1,
    MONITOR_ERROR_EXCHANGE = 2, /* an exchange with the display board failed */
    MONITOR_ERROR_3 = 3,
    MONITOR_ERROR_5 = 5
} MonitorError;

/* MonitorReport.flags */
enum { MONITOR_FLAG_ENABLED = 1, MONITOR_FLAG_PERIODIC = 2 };

typedef struct {
    uint32_t sent, received, errors;
    uint16_t sent_rate, received_rate, error_rate;
    uint16_t success_percent_x100;
    uint16_t peak, average;
} ChannelReport;

typedef struct {
    ChannelReport channels[MONITOR_CHANNELS];
    uint32_t seconds;
    uint8_t flags;
} MonitorReport;

void monitor_init(void);
/* A value that is no MonitorMode changes nothing. */
void monitor_mode(MonitorMode mode);
void monitor_update(uint32_t time);
/* A channel past MONITOR_CHANNELS is ignored. */
void monitor_sent(MonitorChannel channel);
void monitor_received(MonitorChannel channel);
/* A value that is no MonitorError is not counted. */
void monitor_error(MonitorChannel channel, MonitorError error);
const MonitorReport *monitor_report(void);

#endif
