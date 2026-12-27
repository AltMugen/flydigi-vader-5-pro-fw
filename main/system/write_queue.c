#include "system/write_queue.h"
#include "profile/records.h"
#include "storage/records.h"
#include "system/modes.h"
#include <stddef.h>
#include <string.h>

static PendingWrite pending_writes[WRITE_CAPACITY];

void write_queue_init(void)
{
    memset(pending_writes, 0, sizeof(pending_writes));
}

/* The place where the record waits already, or else the first free one. */
static PendingWrite *find_write(uint8_t key)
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

void write_queue_schedule(uint8_t key, const void *data, uint16_t size, uint16_t delay)
{
    PendingWrite *entry = find_write(key);
    if (!entry)
        return;
    entry->key = key;
    entry->active = true;
    entry->delay = delay;
    entry->data = data;
    entry->size = size;
    entry->failures = 0;
}

void write_queue_cancel(uint8_t key)
{
    for (uint8_t i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = pending_writes + i;
        if (p->active && p->key == key)
            p->active = false;
    }
}

/* Only slot-owned live buffers are protected here: their data pointers
 * would be reused when selecting a different profile. Retry transient
 * storage rejection at a finite interval, not every device pass. */
enum { PROFILE_RETRY_DELAY = 10000, PROFILE_MAX_FAILURES = 3 };

static bool slot_key(uint8_t key, uint8_t slot)
{
    return key == KEY_LIGHTING + slot || key == KEY_AUDIO + slot;
}

static bool profile_key(uint8_t key)
{
    return (key >= KEY_LIGHTING && key < KEY_LIGHTING + SLOT_COUNT) ||
           (key >= KEY_AUDIO && key < KEY_AUDIO + SLOT_COUNT);
}

bool write_queue_profile_pending(uint8_t slot)
{
    for (unsigned i = 0; i < WRITE_CAPACITY; ++i)
        if (pending_writes[i].active && slot_key(pending_writes[i].key, slot))
            return true;
    return false;
}

static void save_pending(PendingWrite *p)
{
    RecordStatus status = save_record(p->key, p->data, p->size);
    if (profile_key(p->key) &&
        (status == RECORD_WRITE_FAILED || status == RECORD_LIGHTING_FAILED)) {
        if (p->failures < PROFILE_MAX_FAILURES)
            ++p->failures;
        p->delay = p->failures < PROFILE_MAX_FAILURES ? PROFILE_RETRY_DELAY : 0;
    } else {
        /* Other records and invalid requests retain the existing policy. */
        p->active = false;
    }
}

void write_queue_tick(void)
{
    for (unsigned i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = &pending_writes[i];
        if (!p->active || p->failures >= PROFILE_MAX_FAILURES)
            continue;
        if (p->delay)
            --p->delay;
        if (!p->delay)
            save_pending(p);
    }
}

void write_queue_flush(void)
{
    for (unsigned i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = &pending_writes[i];
        if (p->active)
            save_pending(p);
    }
}
