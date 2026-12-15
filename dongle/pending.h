#ifndef F5_PENDING_H
#define F5_PENDING_H

#include <string.h>
#include "timer.h"
#include "scheduler.h"

/* USB writes timed requests. The main loop chooses one for the next radio reply. */
static void expire_pending(void)
{
    for (int i = 0; i < PENDING_SLOTS; ++i)
        if (pending[i].status.active && clock_time_exceed(pending[i].status.start, RETRY_TIMEOUT_US))
            pending[i].status.active = 0;
}

static inline u8 active_count(void)
{
    u8 count = 0;
    for (int i = 0; i < PENDING_SLOTS; i++)
        if (pending[i].status.active)
            ++count;
    return count;
}

static inline u8 retry_candidate(void)
{
    u8 best = NO_SLOT;
    /* Prefer fewer attempts, then the oldest request at that count. */
    u8 n = active_count();
    if (n > PENDING_SLOTS)
        n = PENDING_SLOTS;
    unsigned limit = retry_limit[n];
    u32 now = clock_time(), age = 0;
    if (!limit)
        return NO_SLOT;
    for (u8 i = 0; i < PENDING_SLOTS; i++) {
        const Pending *item = &pending[i];
        if (!item->status.active || item->status.attempts >= limit)
            continue;
        u32 elapsed = now - item->status.start;
        if (best == NO_SLOT || item->status.attempts < pending[best].status.attempts ||
            (item->status.attempts == pending[best].status.attempts && elapsed > age)) {
            best = i;
            age = elapsed;
        }
    }
    return best;
}

static inline u8 select_pending_slot(void)
{
    u8 best = NO_SLOT;
    for (;;) {
        /* Retiring an exhausted slot changes the limit for the remaining requests. */
        expire_pending();
        if (!active_count())
            break;
        u8 changed = 0;
        for (int i = 0; i < PENDING_SLOTS; i++) {
            if (pending[i].status.active && pending[i].status.attempts >= MAX_ATTEMPTS) {
                pending[i].status.active = 0;
                changed = 1;
            }
        }
        if (changed)
            continue;
        best = retry_candidate();
        break;
    }
    return best;
}

static inline int free_slot(void)
{
    for (u8 i = 0; i < PENDING_SLOTS; ++i)
        if (!pending[i].status.active)
            return i;
    return -1;
}

static inline u8 oldest_pending_slot(void)
{
    u8 best = NO_SLOT;
    u32 now = clock_time(), oldest = 0;
    for (u8 i = 0; i < PENDING_SLOTS; ++i) {
        if (!pending[i].status.active)
            continue;
        u32 age = now - pending[i].status.start;
        if (best == NO_SLOT || age > oldest) {
            oldest = age;
            best = i;
        }
    }
    return best;
}

static inline void save_pending(const u8 *data, u8 n)
{
    expire_pending();
    int index = free_slot();
    /* Replace the oldest request if all four slots are in use. */
    if (index < 0) {
        u8 best = oldest_pending_slot();
        if (best == NO_SLOT)
            return;
        index = best;
        if ((u8)index < PENDING_SLOTS && pending[index].status.active)
            pending[index].status.active = 0;
    }
    Pending *item = &pending[index];
    u32 now = clock_time();
    ++item->status.token;
    item->status.active = 1;
    item->status.attempts = 0;
    item->status.start = now;
    item->status.deadline = now + RETRY_TIMEOUT_US * CLOCK_16M_SYS_TIMER_CLK_1US;
    item->length = n;
    memcpy(item->bytes, data, n);
}

#endif
