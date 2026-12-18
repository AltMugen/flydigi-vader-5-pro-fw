#include "diagnostics.h"
#include <stddef.h>

typedef struct {
    uint8_t id;
    Snapshot *run;
} SnapshotGroup;

Snapshot read_inputs;
Snapshot read_history;
Snapshot read_trace;
Snapshot read_report;
Snapshot read_counters;
Snapshot read_power;
Snapshot read_link;
Snapshot read_fifo;
Snapshot read_radio;
Snapshot read_runtime;
Snapshot read_clock;
Snapshot read_connection;
Snapshot read_haptics;
Snapshot read_identity;

static const SnapshotGroup snapshots[] = {
    {0x10, read_inputs},
    {0x11, read_history},
    {0x12, read_trace},
    {0x13, read_report},
    {0x14, read_counters},
    {0x16, read_power},
    {0x17, read_link},
    {0x1a, read_fifo},
    {0x1b, read_radio},
    {0x1c, read_runtime},
    {0x1d, read_clock},
    {0x1e, read_connection},
    {0x1f, read_haptics},
    {0x20, read_identity},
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
