#include "dock_internal.h"
#include <string.h>

typedef struct {
    uint8_t type, data[36], size;
} DockEvent;

static DockEvent events[2];
static uint8_t head, tail, count;

static int enqueue(uint8_t type, const void *data, uint8_t size)
{
    if (count >= 2)
        return 0;
    DockEvent *event = &events[tail];
    event->type = type;
    event->size = size;
    if (data && size)
        memcpy(event->data, data, size);
    tail = (tail + 1) % 2;
    ++count;
    return 1;
}

void post_dock_status(uint8_t active, uint8_t first, uint8_t second, uint8_t connected)
{
    uint8_t report[] = {active, first, second, connected};
    enqueue(DOCK_CONNECTION, report, sizeof report);
}

void feedback_init(void)
{
    head = 0;
    tail = 0;
    count = 0;
    dock_serial_init();
    dock_init();
}

void feedback_update(uint32_t elapsed)
{
    process_dock_frame();
    dock_tick(elapsed);
    if (dock_colors_pending()) {
        const Color *colors = dock_colors();
        enqueue(DOCK_LIGHTS, colors, sizeof events[0].data);
        clear_dock_colors();
    }
}

uint8_t dock_active(void)
{
    return count != 0;
}

int next_dock_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length)
{
    if (!count)
        return 0;
    DockEvent *event = &events[head];
    uint8_t size = event->size < capacity ? event->size : capacity;
    if (type)
        *type = event->type;
    if (length)
        *length = size;
    if (data && size)
        memcpy(data, event->data, size);
    head = (head + 1) % 2;
    --count;
    return 1;
}

void dock_stats(DockStats *stats)
{
    if (!stats)
        return;
    memset(stats, 0, sizeof *stats);
    DockStats counters;
    dock_serial_stats(&counters);
    stats->sent = counters.sent;
    stats->received = counters.received;
    stats->accepted = counters.accepted;
    stats->busy = counters.busy;
    stats->bad_length = counters.bad_length;
    stats->bad_checksum = counters.bad_checksum;
    stats->handled = counters.handled;
    stats->status = counters.status;
    stats->colors = counters.colors;
    stats->unknown = counters.unknown;
    stats->pending = counters.pending;
    stats->size = counters.size;
    stats->last_received = counters.last_received;
    stats->last_sent = counters.last_sent;
}
