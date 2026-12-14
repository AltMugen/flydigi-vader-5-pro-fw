#ifndef F5_RF_LAYOUT_H
#define F5_RF_LAYOUT_H
#include "platform.h"

/* Shared stock structures, with -fpack-struct. */
typedef struct {
    u32 stride;
    u16 slots;
    u8 in, out;
    u8 *base;
} Queue;

/* A row holds one slot. Derive the stride and count from the backing array. */
#define QUEUE_INIT(buf) {sizeof((buf)[0]), sizeof(buf) / sizeof((buf)[0]), 0, 0, (u8 *)&(buf)}

typedef struct {
    u16 mask, limit;
} AxisMode;

enum { PACKETS_SENT, PACKETS_RECEIVED };

extern const AxisMode axis_modes[6];
extern Queue uart_reply_queue, radio_command_queue;
extern int queue_push(Queue *, const u8 *, int);
extern u8 queue_size(Queue *);
extern u8 *queue_front(Queue *);
extern void queue_pop(Queue *);
extern int queue_command(Queue *, const u8 *, int);
#endif
