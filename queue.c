/* F5 RF queue ABI and operations. Masking and length tests follow the stock image. */
#include "platform.h"
#include "rf_layout.h"

extern void *memcpy(void *, const void *, unsigned);

FN(queue_reset)
void queue_reset(Queue *q)
{
    q->in = 0;
    q->out = 0;
}

FN(queue_push)
int queue_push(Queue *q, const u8 *src, int n)
{
    if (((q->in - q->out) & 255) >= q->slots || n >= q->stride)
        return -1;
    u8 *dst = q->base + (q->in & (q->slots - 1)) * q->stride;
    q->in++;
    memcpy(dst, src, n);
    return 0;
}

FN(queue_size)
u8 queue_size(Queue *q)
{
    return q->in - q->out;
}

FN(queue_pop)
void queue_pop(Queue *q)
{
    ++q->out;
}

FN(queue_front)
u8 *queue_front(Queue *q)
{
    if (q->in == q->out)
        return 0;
    return q->base + (q->out & (q->slots - 1)) * q->stride;
}
