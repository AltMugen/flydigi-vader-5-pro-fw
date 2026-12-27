#ifndef MAIN_WRITE_QUEUE_H
#define MAIN_WRITE_QUEUE_H

#include <stdbool.h>
#include <stdint.h>

/* Flash writes that wait. A record that changes is written when its delay has
 * run out, and a change to a record that is already waiting starts its delay
 * again, so a run of edits costs one write. */

/* A key is a RecordId, or for a record that every slot has the first of its
 * keys plus the slot. */
typedef struct {
    uint8_t key;
    const void *data; /* read when the write happens, not when it is queued */
    uint16_t size;
    uint16_t delay; /* in calls of write_queue_tick() */
    bool active;
    uint8_t failures;
} PendingWrite;

enum { WRITE_CAPACITY = 8 };

void write_queue_init(void);
/* A record that finds every place taken by other records is not queued. */
void write_queue_schedule(uint8_t key, const void *data, uint16_t size, uint16_t delay);
void write_queue_cancel(uint8_t key);
/* Writes the records whose delay has run out. */
void write_queue_tick(void);
/* Writes every waiting record now. */
void write_queue_flush(void);
/* Whether a slot still owns an unwritten live lighting/haptic record. */
bool write_queue_profile_pending(uint8_t slot);

#endif
