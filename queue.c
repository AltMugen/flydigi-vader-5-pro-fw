/* Fixed-stride packet queues. Slot wrapping follows the original bit mask. */
#include <string.h>
#include "app.h"
#include "driver.h"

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

int queue_command(Queue *q, const u8 *p, int n)
{
    u8 msg[sizeof command_storage[0]];
    int send = 0;
    if (n > (int)sizeof msg - 2)
        return 0;
    msg[0] = n;
    msg[1] = 2;
    for (u8 i = 0; i < n; i++)
        msg[i + 2] = p[i];
    irq_disable();
    if (q->in != q->out) {
        u8 *first = q->base + (q->out & (q->slots - 1)) * q->stride;
        /* Stock compares n bytes from the record header, not n+2. */
        for (u8 i = 0; i < (u8)n; i++) {
            if (msg[i] != first[i]) {
                send = 1;
                break;
            }
        }
    } else
        send = 1;
    if (send)
        queue_push(q, msg, n + 2);
    irq_enable();
    return send;
}
