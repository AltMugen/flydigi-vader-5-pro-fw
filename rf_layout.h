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

typedef struct __attribute__((aligned(2))) {
    u16 mask, limit;
} AxisMode;

typedef struct __attribute__((aligned(2))) {
    u16 sent, received;
} PacketCounts;

extern PacketCounts packet_counter;
extern const AxisMode axis_modes[6];
extern Queue command_queue, reply_queue;
extern int queue_push(Queue *, const u8 *, int);
extern u8 queue_size(Queue *);
extern u8 *queue_front(Queue *);
extern void queue_pop(Queue *);
extern int queue_command(Queue *, const u8 *, int);
#endif
