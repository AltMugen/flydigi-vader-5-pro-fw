#include "diagnostics.h"
#include "legacy.h"
#include "command.h"
#include <string.h>
#include <stddef.h>

typedef struct {
    uint8_t id;
    Snapshot *run;
} SnapshotGroup;

Snapshot read_inputs;
Snapshot read_processed;
Snapshot read_legacy;
Snapshot read_raw_imu;
Snapshot read_feedback;
Snapshot read_power;
Snapshot read_reserved;
Snapshot read_dock;
Snapshot read_radio;
Snapshot read_runtime;
Snapshot read_transport;
Snapshot read_dock_stats;
Snapshot read_haptics;
Snapshot read_keyboard;

static const SnapshotGroup snapshots[] = {
    {0x10, read_inputs},
    {0x11, read_processed},
    {0x12, read_legacy},
    {0x13, read_raw_imu},
    {0x14, read_feedback},
    {0x16, read_power},
    {0x17, read_reserved},
    {0x1a, read_dock},
    {0x1b, read_radio},
    {0x1c, read_runtime},
    {0x1d, read_transport},
    {0x1e, read_dock_stats},
    {0x1f, read_haptics},
    {0x20, read_keyboard},
    {0, NULL},
};

uint8_t snapshot(uint8_t group, const uint8_t *data, uint8_t size,
                 uint8_t *out, uint8_t capacity, uint8_t *written)
{
    if (!out || !written)
        return 0xfd;
    *written = 0;
    for (unsigned i = 0; snapshots[i].run; i++) {
        if (snapshots[i].id == group) {
            uint8_t n = snapshots[i].run(out, capacity);
            if (!n)
                return 0xff;
            *written = n;
            return 0;
        }
    }
    return 0xfe;
}

enum { SUBSCRIPTIONS = 4 };

typedef struct {
    uint8_t active, group, period, elapsed;
    uint8_t valid, size, previous[MAX_REPLY];
} Subscription;

static Subscription subscriptions[SUBSCRIPTIONS];

static Snapshot *find_snapshot(uint8_t group)
{
    for (unsigned i = 0; snapshots[i].run; ++i)
        if (snapshots[i].id == group)
            return snapshots[i].run;
    return NULL;
}

uint8_t subscribe(uint8_t group, uint8_t period, uint8_t enabled)
{
    if (!find_snapshot(group))
        return 0xfe;
    if (!period)
        period = 1;
    int i = 0;
    int free_slot = -1;
    for (; i < SUBSCRIPTIONS; ++i) {
        Subscription *s = &subscriptions[i];
        if (s->active && s->group == group) {
            if (!enabled) {
                s->active = 0;
                s->valid = 0;
                s->size = 0;
            } else {
                s->period = period;
            }
            return 0;
        }
        if (!s->active && free_slot < 0)
            free_slot = i;
    }
    if (!enabled)
        return 0;
    if (free_slot < 0)
        return 0xff;

    Subscription *s = &subscriptions[free_slot];
    s->active = 1;
    s->group = group;
    s->period = period;
    s->elapsed = 0;
    s->valid = 0;
    s->size = 0;
    memset(s->previous, 0, sizeof s->previous);
    return 0;
}
