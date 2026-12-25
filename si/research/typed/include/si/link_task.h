#ifndef SI_LINK_TASK_H
#define SI_LINK_TASK_H
#include <stdbool.h>
#include <stdint.h>
/* Semantic model of stock 28-byte link task record. Original intrusive
 * next/prev pointers are represented as a bounded order of task handles. */
enum {SI_LINK_TASK_MAX=8};
typedef struct {
    uint8_t kind,flags,used,sequence,quota,remaining;
    uint16_t mode,slot,slot_default;
} SiLinkTask;
typedef struct {
    SiLinkTask task[SI_LINK_TASK_MAX];
    uint8_t order[SI_LINK_TASK_MAX],count,timer;
    uint8_t current; /* zero means none, otherwise task index + 1 */
} SiLinkScheduler;
typedef struct {
    void*ctx;
    uint32_t (*stop)(void*,uint8_t);
    void (*start)(void*,uint8_t);
    void (*timer_reset)(void*,uint8_t,uint32_t);
    void (*timer_set)(void*,uint8_t,uint16_t);
    void (*irq)(void*,bool);
    uint8_t (*timer_alloc)(void*);
    void (*timer_release)(void*,uint8_t);
} SiLinkHooks;
bool si_link_task_switch(SiLinkScheduler*s,uint8_t next,SiLinkHooks h);
void si_link_task_schedule(SiLinkScheduler*s,uint8_t forced,SiLinkHooks h);
/* Stock interval policy uses a two-entry candidate scratch array.
 * For valid task lists (at most two mode 32/128 candidates). */
bool si_link_task_intervals(SiLinkScheduler*s,uint8_t id);
/* Stock list membership changes with callback-only timer/IRQ operations.
 * Reject IDs outside the bounded model and unsupported candidate counts. */
bool si_link_task_add(SiLinkScheduler*s,uint8_t id,SiLinkHooks h);
void si_link_task_remove(SiLinkScheduler*s,uint8_t id,SiLinkHooks h);
#endif
