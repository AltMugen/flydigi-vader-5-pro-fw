#include "system/write_queue.h"
#include "profile/records.h"
#include <stddef.h>
#include <string.h>

static PendingWrite pending_writes[WRITE_CAPACITY];

void write_queue_init(void)
{
    memset(pending_writes, 0, sizeof(pending_writes));
}

/* The place where the record waits already, or else the first free one. */
static PendingWrite *find_write(RecordId key)
{
    PendingWrite *empty = NULL;
    for (int i = 0; i < WRITE_CAPACITY; ++i) {
        if (pending_writes[i].active) {
            if (pending_writes[i].key == key)
                return &pending_writes[i];
        } else if (!empty) {
            empty = &pending_writes[i];
        }
    }
    return empty;
}

void write_queue_schedule(RecordId key, const void *data, uint16_t size, uint16_t delay)
{
    PendingWrite *entry = find_write(key);
    if (!entry)
        return;
    entry->key = key;
    entry->active = true;
    entry->delay = delay;
    entry->data = data;
    entry->size = size;
}

void write_queue_cancel(RecordId key)
{
    for (uint8_t i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = pending_writes + i;
        if (p->active && p->key == key)
            p->active = false;
    }
}

void write_queue_tick(void)
{
    for (unsigned i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = &pending_writes[i];
        if (!p->active)
            continue;
        if (p->delay)
            --p->delay;
        if (!p->delay) {
            save_record(p->key, p->data, p->size);
            p->active = false;
        }
    }
}

void write_queue_flush(void)
{
    for (unsigned i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = &pending_writes[i];
        if (p->active) {
            save_record(p->key, p->data, p->size);
            p->active = false;
        }
    }
}
