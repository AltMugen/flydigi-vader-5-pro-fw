#ifndef MAIN_RAM_CODE_H
#define MAIN_RAM_CODE_H

/* Places a function in SRAM. Reset_Handler copies the section there from
 * flash along with the initialized data, and the linker bridges the calls
 * to and from flash.
 *
 * The factory image runs its per-sample input and mapping arithmetic, the
 * transport queues and the clock setup this way, and this firmware keeps the
 * same set. The likely reason is speed: the core runs at 144 MHz and every
 * fetch from flash waits two cycles. That has not been measured here, so a
 * function should not be moved either way without timing it on the
 * controller. */
#define RAM_CODE __attribute__((section(".ramfunc")))

#endif
