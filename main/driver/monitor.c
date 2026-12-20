#include "driver/monitor.h"
#include <string.h>

enum {
    /* The rates are counted over this long. */
    UPDATE_PERIOD_MS = 1000,
    INTERVAL_SLOW_MS = 1000,
    INTERVAL_FAST_MS = 100,
};

/* The counter of each MonitorError within Channel.errors. */
enum { SLOT_ERROR_1, SLOT_ERROR_EXCHANGE, SLOT_ERROR_3, SLOT_ERROR_5, ERROR_SLOTS };

typedef struct {
    uint32_t sent, received;
    uint32_t errors[ERROR_SLOTS];
    uint32_t sent_rate, received_rate, error_rate;
    float success_percent;
    float error_percent; /* kept from the factory image, unused */
    uint32_t peak, average;
    uint32_t last_sent, last_received, last_errors;
} Channel;

typedef struct {
    Channel channels[MONITOR_CHANNELS];
    uint32_t last_update;
    uint32_t started; /* kept from the factory image, unused */
    uint32_t seconds;
    uint8_t enabled, periodic;
    uint16_t interval; /* kept from the factory image, unused */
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
        case MONITOR_OFF:
            monitor_init();
            break;
        case MONITOR_COUNTING:
            monitor_init();
            monitor.enabled = 1;
            break;
        case MONITOR_PERIODIC_1S:
            monitor_init();
            monitor.enabled = 1;
            monitor.periodic = 1;
            monitor.interval = INTERVAL_SLOW_MS;
            break;
        case MONITOR_PERIODIC_100MS:
            monitor_init();
            monitor.enabled = 1;
            monitor.periodic = 1;
            monitor.interval = INTERVAL_FAST_MS;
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
    return c->errors[SLOT_ERROR_1] + c->errors[SLOT_ERROR_EXCHANGE] + c->errors[SLOT_ERROR_3] +
           c->errors[SLOT_ERROR_5];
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
        if (time - monitor.last_update < UPDATE_PERIOD_MS)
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
        case MONITOR_ERROR_1:
            ++c->errors[SLOT_ERROR_1];
            break;
        case MONITOR_ERROR_EXCHANGE:
            ++c->errors[SLOT_ERROR_EXCHANGE];
            break;
        case MONITOR_ERROR_3:
            ++c->errors[SLOT_ERROR_3];
            break;
        case MONITOR_ERROR_5:
            ++c->errors[SLOT_ERROR_5];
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
    report.flags = monitor.enabled ? MONITOR_FLAG_ENABLED : 0;
    if (monitor.periodic)
        report.flags |= MONITOR_FLAG_PERIODIC;
    return &report;
}
