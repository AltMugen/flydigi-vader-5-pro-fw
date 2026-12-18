#include "mapping.h"

typedef struct {
    MappingRequest items[4];
    uint8_t read, write, count;
} RequestQueue;

static RequestQueue queue;

static inline int enqueue(RequestQueue *q, const MappingRequest *request)
{
    if (q->count >= 4)
        return -1;
    MappingRequest *entry = q->items + q->write;
    entry->action = request->action;
    entry->slot = request->slot;
    entry->record = request->record;
    entry->size = request->size;
    q->write = (q->write + 1) % 4;
    ++q->count;
    return 0;
}

void mapping_enqueue(uint8_t slot, const uint8_t *record, uint16_t size)
{
    MappingRequest request = {0, slot, record, size};
    enqueue(&queue, &request);
}

static inline int dequeue(RequestQueue *q, MappingRequest *request)
{
    if (!q->count)
        return -1;
    *request = q->items[q->read];
    q->read = (q->read + 1) % 4;
    --q->count;
    return 0;
}

void mapping_drain(void)
{
    MappingRequest request;
    while (dequeue(&queue, &request) == 0) {
        if (!request.action)
            mapping_reload(&request);
    }
}
