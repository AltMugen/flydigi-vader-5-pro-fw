#ifndef MAIN_IRQ_H
#define MAIN_IRQ_H

#include <stdint.h>
#include <stm32f10x.h>

/* The pre-emption priority of every interrupt the firmware enables, lower
 * first. The sub-priority is always 0.
 *
 * The processor has four priority bits, and the grouping says how many of
 * them are the pre-emption priority. irq_init() makes it three, and the two
 * serial lines are enabled under that. usb_hardware_init() then makes it two
 * for the rest of the run, as the factory image does, without rewriting what
 * is already set. The register values, in hexadecimal:
 *
 *                   grouping   value   read after the switch
 *   link UART       3 bits     00      pre-emption 0, sub-priority 0
 *   dock UART       3 bits     a0      pre-emption 2, sub-priority 2
 *   USB             2 bits     80      pre-emption 2, sub-priority 0
 *   USB wake-up     2 bits     00      pre-emption 0, sub-priority 0
 *   tick timers     2 bits     00      pre-emption 0, sub-priority 0
 *
 * So while the firmware runs, USB and the dock line do not interrupt each
 * other, and USB goes first when both wait. Everything else interrupts them.
 * The same numbers enabled in another order would give other values: 5 does
 * not fit in two bits. */
typedef enum {
    IRQ_PRIORITY_LINK_UART = 0,
    IRQ_PRIORITY_TICK_TIMER = 0,
    IRQ_PRIORITY_USB_WAKEUP = 0,
    IRQ_PRIORITY_USB = 2,
    IRQ_PRIORITY_DOCK_UART = 5,
} IrqPriority;

/* Sets the grouping that the priorities enabled next are encoded with. Comes
 * before every other init. */
void irq_init(void);
/* Sets the priority of one interrupt and enables it. */
void irq_enable(IRQn_Type irq, IrqPriority priority);

#endif
