/* Fixed-stride packet queues with a power-of-two slot count. */
#include <string.h>
#include "driver.h"
#include "queue.h"

STATIC_ASSERT(queue_layout, sizeof(Queue) == 12 && offsetof(Queue, in) == 6 &&
                                offsetof(Queue, out) == 7 && offsetof(Queue, base) == 8);

static u8 *queue_slot(const Queue *q, u8 index)
{
    return q->base + (index & (q->slots - 1)) * q->stride;
}

void queue_reset(Queue *q)
{
    q->in = 0;
    q->out = 0;
}

int queue_push(Queue *q, const void *src, int n)
{
    if (queue_size(q) >= q->slots || (u32)n > q->stride)
        return -1;
    u8 *dst = queue_slot(q, q->in);
    q->in++;
    memcpy(dst, src, n);
    return 0;
}

u8 queue_size(const Queue *q)
{
    return q->in - q->out;
}

void queue_pop(Queue *q)
{
    ++q->out;
}

void queue_remove_at(Queue *q, u8 position)
{
    u8 count = queue_size(q);
    if (position >= count)
        return;
    for (u8 i = position; i + 1 < count; ++i) {
        memcpy(queue_slot(q, q->out + i), queue_slot(q, q->out + i + 1), q->stride);
    }
    --q->in;
}

void *queue_front(const Queue *q)
{
    if (q->in == q->out)
        return NULL;
    return queue_slot(q, q->out);
}

int queue_command(Queue *q, const u8 *p, int n)
{
    Command msg;
    if ((unsigned)n > sizeof msg.data || n + offsetof(Command, data) > q->stride)
        return QUEUE_COMMAND_INVALID;
    msg.length = n;
    msg.repeats = COMMAND_REPEATS;
    memcpy(msg.data, p, n);

    /* A radio ACK can retire the head while a USB/UART command is being
     * queued. Compare and publish the complete record under IRQ exclusion
     * on both chips. The transport retry count is not part of its identity. */
    u8 irq = irq_disable();
    const Command *first = queue_front(q);
    int result;
    if (first && first->length == n && memcmp(first->data, msg.data, n) == 0)
        result = QUEUE_COMMAND_DUPLICATE;
    else if (queue_push(q, &msg, n + (int)offsetof(Command, data)) == 0)
        result = QUEUE_COMMAND_QUEUED;
    else
        result = QUEUE_COMMAND_FULL;
    irq_restore(irq);
    return result;
}
