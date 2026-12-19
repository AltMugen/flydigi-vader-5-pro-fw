#include "queue.h"
#include "startup/ram_calls.h"
#include <string.h>

/* The counters wrap at 256. Only the slot index wraps at the queue capacity. */
RAM_CODE uint8_t queue_count(const PacketQueue *queue)
{
    return queue->write - queue->read;
}

static Packet *slot(const PacketQueue *queue, uint8_t index)
{
    unsigned pos = index & (queue->capacity - 1);
    return (Packet *)(queue->buffer + queue->stride * pos);
}

RAM_CODE int queue_push(PacketQueue *queue, const void *data, uint32_t size)
{
    if (queue_count(queue) >= (uint8_t)queue->capacity)
        return 1;
    if (size > PACKET_CAPACITY)
        return 2;

    Packet *packet = slot(queue, queue->write++);
    packet->size = size;
    packet->offset = 2;
    memcpy(packet->data, data, size);
    return 0;
}

RAM_CODE Packet *queue_peek(const PacketQueue *queue)
{
    if (!queue_count(queue))
        return NULL;
    return slot(queue, queue->read);
}

RAM_CODE void queue_pop(PacketQueue *queue)
{
    if (queue_count(queue))
        ++queue->read;
}
