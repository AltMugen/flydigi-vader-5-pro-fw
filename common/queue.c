/* Fixed-stride packet queues. Slot wrapping follows the original bit mask. */
#include <string.h>
#include "driver.h"
#include "app.h"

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
    if (((q->in - q->out) & 0xff) >= q->slots || (u32)n >= q->stride)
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

void *queue_front(const Queue *q)
{
    if (q->in == q->out)
        return NULL;
    return queue_slot(q, q->out);
}

int queue_command(Queue *q, const u8 *p, int n)
{
    union {
        Command cmd;
        u8 raw[sizeof(Command)];
    } msg;
    const u8 *bytes = msg.raw;
    int send = 0;
    if (n > (int)sizeof msg.cmd.data)
        return 0;
    msg.cmd.length = n;
    msg.cmd.repeats = COMMAND_REPEATS;
    for (u8 i = 0; i < n; i++)
        msg.cmd.data[i] = p[i];
#ifdef F5_CONTROLLER
    irq_disable();
#endif
    if (q->in != q->out) {
        const u8 *first = queue_slot(q, q->out);
        /* Stock compares n bytes starting at the record header. */
        for (u8 i = 0; i < (u8)n; i++) {
            if (bytes[i] != first[i]) {
                send = 1;
                break;
            }
        }
    } else
        send = 1;
    /* Stock returns the comparison result even when the queue is full. */
    if (send)
        queue_push(q, &msg, n + offsetof(Command, data));
#ifdef F5_CONTROLLER
    irq_enable();
#endif
    return send;
}
