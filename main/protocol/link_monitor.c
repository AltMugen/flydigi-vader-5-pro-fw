#include "protocol/link_monitor.h"
#include <stdbool.h>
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

/* What is counted since the last monitor_mode(). */
typedef struct {
    Channel channels[MONITOR_CHANNELS];
    uint32_t last_update; /* time of the last pass of monitor_update(), 0 before the first */
    uint32_t started;     /* kept from the factory image, unused */
    uint32_t seconds;     /* passes of monitor_update() that counted rates */
    bool enabled, periodic;
    uint16_t interval; /* kept from the factory image, unused */
} Counters;

static struct {
    Counters counters;
    /* What monitor_report() hands out. monitor_init() leaves it alone. */
    MonitorReport report;
} monitor;

void monitor_init(void)
{
    memset(&monitor.counters, 0, sizeof monitor.counters);
}

void monitor_mode(MonitorMode mode)
{
    switch (mode) {
        case MONITOR_OFF:
            monitor_init();
            break;
        case MONITOR_COUNTING:
            monitor_init();
            monitor.counters.enabled = true;
            break;
        case MONITOR_PERIODIC_1S:
            monitor_init();
            monitor.counters.enabled = true;
            monitor.counters.periodic = true;
            monitor.counters.interval = INTERVAL_SLOW_MS;
            break;
        case MONITOR_PERIODIC_100MS:
            monitor_init();
            monitor.counters.enabled = true;
            monitor.counters.periodic = true;
            monitor.counters.interval = INTERVAL_FAST_MS;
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
    if (monitor.counters.seconds)
        c->average = sent / monitor.counters.seconds;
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
    if (monitor.counters.enabled) {
        if (!monitor.counters.last_update) {
            monitor.counters.last_update = time;
            monitor.counters.started = time;
            return;
        }
        if (time - monitor.counters.last_update < UPDATE_PERIOD_MS)
            return;

        ++monitor.counters.seconds;
        for (Channel *c = monitor.counters.channels;
             c < monitor.counters.channels + MONITOR_CHANNELS; ++c)
            update_channel(c);
        monitor.counters.last_update = time;
    }
}

void monitor_sent(MonitorChannel channel)
{
    if (monitor.counters.enabled && channel < MONITOR_CHANNELS)
        ++monitor.counters.channels[channel].sent;
}

void monitor_received(MonitorChannel channel)
{
    if (monitor.counters.enabled && channel < MONITOR_CHANNELS)
        ++monitor.counters.channels[channel].received;
}

void monitor_error(MonitorChannel channel, MonitorError error)
{
    if (!monitor.counters.enabled || channel >= MONITOR_CHANNELS)
        return;

    Channel *c = &monitor.counters.channels[channel];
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
        const Channel *c = &monitor.counters.channels[i];
        ChannelReport *out = &monitor.report.channels[i];
        out->sent = c->sent;
        out->received = c->received;
        out->errors = error_count(c);
        out->sent_rate = c->sent_rate;
        out->received_rate = c->received_rate;
        out->error_rate = c->error_rate;
        out->success_percent_x100 = (uint16_t)(c->success_percent * 100.0f);
        out->peak = c->peak;
        out->average = c->average;
    }
    monitor.report.seconds = monitor.counters.seconds;
    monitor.report.flags = monitor.counters.enabled ? MONITOR_FLAG_ENABLED : 0;
    if (monitor.counters.periodic)
        monitor.report.flags |= MONITOR_FLAG_PERIODIC;
    return &monitor.report;
}
