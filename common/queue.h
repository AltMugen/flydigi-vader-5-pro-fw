#ifndef F5_QUEUE_H
#define F5_QUEUE_H
#include <stddef.h>
#include "platform.h"

/* The stock mask uses slots - 1 even for 12-slot command queues.
 * A burst starting at zero overwrites the first four slots at indices 4..7. */
enum { COMMAND_SLOTS = 12, COMMAND_REPEATS = 2 };

/* Each peer sequence change consumes one repeat. */
typedef struct {
    u8 length, repeats;
    u8 data[37];
} Command;
STATIC_ASSERT(command_size, sizeof(Command) == 39 && offsetof(Command, data) == 2);

typedef struct {
    u32 stride;
    u16 slots;
    u8 in, out;
    u8 *base;
} Queue;

/* A row holds one slot. Derive the stride and count from the backing array. */
#define QUEUE_INIT(buf) {sizeof((buf)[0]), sizeof(buf) / sizeof((buf)[0]), 0, 0, (u8 *)&(buf)}

void queue_reset(Queue *q);
/* Returns 0 on success or -1 if full or n >= stride. */
int queue_push(Queue *q, const void *src, int n);
u8 queue_size(const Queue *q);
void *queue_front(const Queue *q);
void queue_pop(Queue *q);
/* A nonzero result means the command differed from the front, even if
 * queue_push rejected it. Callers use this result to advance their state. */
int queue_command(Queue *q, const u8 *p, int n);

#endif
