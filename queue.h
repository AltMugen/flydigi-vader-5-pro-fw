#ifndef F5_QUEUE_H
#define F5_QUEUE_H
#include "platform.h"

/* A radio command is retired after two peer sequence changes. */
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

extern Queue usb_tx_queue, short_queue;
extern Queue uart_reply_queue, radio_command_queue;
void queue_reset(Queue *q);
int queue_push(Queue *, const void *, int);
u8 queue_size(Queue *);
void *queue_front(Queue *);
void queue_pop(Queue *);
int queue_command(Queue *, const u8 *, int);
#endif
