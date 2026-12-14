#ifndef F5_QUEUE_H
#define F5_QUEUE_H
#include "platform.h"

/* The stock mask uses slots - 1 even for the two 12-slot queues.
 * A burst starting at zero overwrites the first four slots at indices 4..7. */
enum { COMMAND_SLOTS = 12, COMMAND_REPEATS = 2 };

/* Each peer sequence change consumes one repeat. */
typedef struct {
    u8 length, repeats;
    u8 data[37];
} Command;
STATIC_ASSERT(command_size, sizeof(Command) == 39);

typedef struct {
    u32 stride;
    u16 slots;
    u8 in, out;
    u8 *base;
} Queue;

/* A row holds one slot. Derive the stride and count from the backing array. */
#define QUEUE_INIT(buf) {sizeof((buf)[0]), sizeof(buf) / sizeof((buf)[0]), 0, 0, (u8 *)&(buf)}

extern u8 usb_tx_pool[4][80];
extern Command command_storage[COMMAND_SLOTS], reply_storage[COMMAND_SLOTS];
extern Queue usb_tx_queue;
extern Queue uart_reply_queue, radio_command_queue;
void queue_reset(Queue *q);
int queue_push(Queue *q, const void *src, int n);
u8 queue_size(const Queue *q);
void *queue_front(const Queue *q);
void queue_pop(Queue *q);
int queue_command(Queue *q, const u8 *p, int n);

#endif
