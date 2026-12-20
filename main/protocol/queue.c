#include "protocol/queue.h"
#include "base/ram_code.h"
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

RAM_CODE QueueStatus queue_push(PacketQueue *queue, const void *data, uint32_t size)
{
    if (queue_count(queue) >= (uint8_t)queue->capacity)
        return QUEUE_FULL;
    if (size > PACKET_CAPACITY)
        return QUEUE_TOO_LONG;

    Packet *packet = slot(queue, queue->write++);
    packet->size = size;
    packet->offset = 2;
    memcpy(packet->data, data, size);
    return QUEUE_OK;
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
