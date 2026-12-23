#ifndef F5_QUEUE_H
#define F5_QUEUE_H
#include <stddef.h>
#include "platform.h"

/* Slot counts must be powers of two: queue_slot masks the 8-bit cursors,
 * which wrap at 256. */
enum { COMMAND_SLOTS = 8, COMMAND_REPEATS = 2 };
#define IS_POWER_OF_TWO(n) ((n) > 0 && ((n) & ((n) - 1)) == 0)
STATIC_ASSERT(command_slots, IS_POWER_OF_TWO(COMMAND_SLOTS));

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
/* Returns 0 on success or -1 if full or n > stride. */
int queue_push(Queue *q, const void *src, int n);
u8 queue_size(const Queue *q);
void *queue_front(const Queue *q);
void queue_pop(Queue *q);
/* Removes one queued slot by its position from the front and keeps the rest
 * in order. Ignored when position is past the occupied entries. */
void queue_remove_at(Queue *q, u8 position);
/* Only QUEUE_COMMAND_QUEUED reserves a new slot. An exact payload already
 * at the front remains pending with its existing retry count. A caller
 * that requires a new command must not advance on full or duplicate. */
enum {
    QUEUE_COMMAND_INVALID = -2, QUEUE_COMMAND_FULL = -1,
    QUEUE_COMMAND_DUPLICATE = 0, QUEUE_COMMAND_QUEUED = 1
};
int queue_command(Queue *q, const u8 *p, int n);

#endif
