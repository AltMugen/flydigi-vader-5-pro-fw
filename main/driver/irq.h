#ifndef MAIN_IRQ_H
#define MAIN_IRQ_H

#include <stdbool.h>
#include <stdint.h>
#include <stm32f10x.h>

/* The processor keeps four priority bits for each interrupt. irq_init() makes
 * the upper two the pre-emption priority and the lower two the sub-priority,
 * once, for the whole run. An interrupt pre-empts another only with a lower
 * pre-emption priority; of two that wait with the same one, the lower
 * sub-priority goes first. */
enum { IRQ_SUB_BITS = 2 };

#define IRQ_LEVEL(preemption, sub) ((preemption) << IRQ_SUB_BITS | (sub))

/* The priority of every interrupt the firmware enables, lower first:
 *
 *                   pre-emption   sub-priority   register
 *   link UART       0             0              00
 *   tick timers     0             0              00
 *   USB wake-up     0             0              00
 *   USB             2             0              80
 *   dock UART       2             2              a0
 *
 * So USB and the dock line do not interrupt each other, and USB goes first
 * when both wait. Everything else interrupts them. These are the register
 * values of the factory image while it runs. It set them under two groupings,
 * the serial lines under three bits of pre-emption priority and the rest under
 * two, which left the dock line at a0. */
typedef enum {
    IRQ_PRIORITY_LINK_UART = IRQ_LEVEL(0, 0),
    IRQ_PRIORITY_TICK_TIMER = IRQ_LEVEL(0, 0),
    IRQ_PRIORITY_USB_WAKEUP = IRQ_LEVEL(0, 0),
    IRQ_PRIORITY_USB = IRQ_LEVEL(2, 0),
    IRQ_PRIORITY_DOCK_UART = IRQ_LEVEL(2, 2),
} IrqPriority;

/* Sets the grouping of the priority bits. Comes before every other init. */
void irq_init(void);
/* Sets the priority of one interrupt and enables it. */
void irq_enable(IRQn_Type irq, IrqPriority priority);

/* Keeps one interrupt away from the main loop while the others go on. When
 * irq_hold() returns, the interrupt is not taken any more. It returns whether
 * the interrupt was enabled, and irq_release() takes that and enables only
 * what was, so the two nest and work before the interrupt is set up. One that
 * arrived in between is taken before irq_release() returns. */
bool irq_hold(IRQn_Type irq);
void irq_release(IRQn_Type irq, bool enabled);

/* What an interrupt handler hands to the main loop needs no more than these.
 * The processor has one core and no data cache, so memory sees the accesses
 * in the order the compiler leaves them, and the barriers here keep the
 * compiler from moving any across. */

/* Keeps the order of the memory accesses before and after it. */
static inline void irq_barrier(void)
{
    __asm volatile("" : : : "memory");
}

/* Masks every interrupt and returns what irq_unmask() restores, so that the
 * two nest and work where interrupts are masked already. Interrupts that
 * arrive in between are taken after irq_unmask(). */
static inline uint32_t irq_mask(void)
{
    uint32_t primask;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask) : : "memory");
    return primask;
}

static inline void irq_unmask(uint32_t primask)
{
    __asm volatile("msr primask, %0" : : "r"(primask) : "memory");
}

#endif
