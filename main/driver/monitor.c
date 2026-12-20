#include "monitor.h"
#include <string.h>

typedef struct {
    uint32_t sent, received;
    uint32_t errors[4];
    uint32_t sent_rate, received_rate, error_rate;
    float success_percent, error_percent;
    uint32_t peak, average;
    uint32_t last_sent, last_received, last_errors;
} Channel;

typedef struct {
    Channel channels[MONITOR_CHANNELS];
    uint32_t last_update, started, seconds;
    uint8_t enabled, periodic;
    uint16_t interval;
} Monitor;

static Monitor monitor;
static MonitorReport report;

void monitor_init(void)
{
    memset(&monitor, 0, sizeof monitor);
}

void monitor_mode(uint8_t mode)
{
    switch (mode) {
        case 0:
            monitor_init();
            break;
        case 1:
            monitor_init();
            monitor.enabled = 1;
            break;
        case 2:
            monitor_init();
            monitor.enabled = 1;
            monitor.periodic = 1;
            monitor.interval = 1000;
            break;
        case 3:
            monitor_init();
            monitor.enabled = 1;
            monitor.periodic = 1;
            monitor.interval = 100;
            break;
        default:
            break;
    }
}

static uint32_t sent_count(const volatile Channel *c)
{
    return c->sent;
}

static uint32_t error_count(const Channel *c)
{
    return c->errors[0] + c->errors[1] + c->errors[2] + c->errors[3];
}

static void update_channel(Channel *c)
{
    uint32_t received = c->received;
    uint32_t sent = sent_count(c);

    c->sent_rate = sent - c->last_sent;
    c->received_rate = received - c->last_received;
    uint32_t failed = error_count(c);
    c->error_rate = failed - c->last_errors;

    if (c->sent_rate > c->peak)
        c->peak = c->sent_rate;
    if (monitor.seconds)
        c->average = sent / monitor.seconds;
    if (received) {
        c->success_percent = (float)(received - failed) * 100.0f / (float)received;
        c->error_percent = (float)failed * 100.0f / (float)received;
    }

    c->last_sent = sent;
    c->last_received = received;
    c->last_errors = failed;
}

void monitor_update(uint32_t time)
{
    if (monitor.enabled) {
        if (!monitor.last_update) {
            monitor.last_update = time;
            monitor.started = time;
            return;
        }
        if (time - monitor.last_update < 1000)
            return;

        ++monitor.seconds;
        for (Channel *c = monitor.channels; c < monitor.channels + MONITOR_CHANNELS; ++c)
            update_channel(c);
        monitor.last_update = time;
    }
}

void monitor_sent(uint8_t channel)
{
    if (monitor.enabled && channel < MONITOR_CHANNELS)
        ++monitor.channels[channel].sent;
}

void monitor_received(uint8_t channel)
{
    if (monitor.enabled && channel < MONITOR_CHANNELS)
        ++monitor.channels[channel].received;
}

void monitor_error(uint8_t channel, uint8_t error)
{
    if (!monitor.enabled || channel >= MONITOR_CHANNELS)
        return;

    Channel *c = &monitor.channels[channel];
    switch (error) {
        case 1:
            ++c->errors[0];
            break;
        case 2:
            ++c->errors[1];
            break;
        case 3:
            ++c->errors[2];
            break;
        case 5:
            ++c->errors[3];
            break;
        default:
            break;
    }
}

const MonitorReport *monitor_report(void)
{
    for (uint8_t i = 0; i < MONITOR_CHANNELS; ++i) {
        const Channel *c = &monitor.channels[i];
        report.channels[i].sent = c->sent;
        report.channels[i].received = c->received;
        report.channels[i].errors = error_count(c);
        report.channels[i].sent_rate = c->sent_rate;
        report.channels[i].received_rate = c->received_rate;
        report.channels[i].error_rate = c->error_rate;
        report.channels[i].success_percent_x100 = (uint16_t)(c->success_percent * 100.0f);
        report.channels[i].peak = c->peak;
        report.channels[i].average = c->average;
    }
    report.seconds = monitor.seconds;
    report.flags = monitor.enabled;
    if (monitor.periodic)
        report.flags |= 2;
    return &report;
}
