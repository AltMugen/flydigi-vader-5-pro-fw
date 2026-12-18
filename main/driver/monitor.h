#ifndef MAIN_MONITOR_H
#define MAIN_MONITOR_H

#include <stdint.h>

enum { MONITOR_CHANNELS = 3 };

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
void monitor_mode(uint8_t mode);
void monitor_update(uint32_t time);
void monitor_sent(uint8_t channel);
void monitor_received(uint8_t channel);
void monitor_error(uint8_t channel, uint8_t error);
const MonitorReport *monitor_report(void);

#endif
