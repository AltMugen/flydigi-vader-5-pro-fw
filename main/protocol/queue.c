#include "queue.h"
#include <stddef.h>

void *flash_memcpy(void *dst, const void *src, size_t size);

/* The counters wrap at 256. Only the slot index wraps at the queue capacity. */
uint8_t ram_queue_count(const PacketQueue *queue)
{
    return queue->write - queue->read;
}

static Packet *slot(const PacketQueue *queue, uint8_t index)
{
    unsigned pos = index & (queue->capacity - 1);
    return (Packet *)(queue->buffer + queue->stride * pos);
}

int ram_queue_push(PacketQueue *queue, const void *data, uint32_t size)
{
    if (ram_queue_count(queue) >= (uint8_t)queue->capacity)
        return 1;
    if (size > PACKET_CAPACITY)
        return 2;

    Packet *packet = slot(queue, queue->write++);
    packet->size = size;
    packet->offset = 2;
    flash_memcpy(packet->data, data, size);
    return 0;
}

Packet *ram_queue_peek(const PacketQueue *queue)
{
    if (!ram_queue_count(queue))
        return NULL;
    return slot(queue, queue->read);
}

void ram_queue_pop(PacketQueue *queue)
{
    if (ram_queue_count(queue))
        ++queue->read;
}
