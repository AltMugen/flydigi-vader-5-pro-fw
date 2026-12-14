/* F5 RF queue ABI and operations. Masking and length tests follow the stock image. */
#include "platform.h"
#include "rf_layout.h"

extern void *memcpy(void *, const void *, unsigned);

void queue_reset(Queue *q)
{
    q->in = 0;
    q->out = 0;
}

int queue_push(Queue *q, const u8 *src, int n)
{
    if (((q->in - q->out) & 255) >= q->slots || (u32)n >= q->stride)
        return -1;
    u8 *dst = q->base + (q->in & (q->slots - 1)) * q->stride;
    q->in++;
    memcpy(dst, src, n);
    return 0;
}

u8 queue_size(Queue *q)
{
    return q->in - q->out;
}

void queue_pop(Queue *q)
{
    ++q->out;
}

u8 *queue_front(Queue *q)
{
    if (q->in == q->out)
        return 0;
    return q->base + (q->out & (q->slots - 1)) * q->stride;
}
