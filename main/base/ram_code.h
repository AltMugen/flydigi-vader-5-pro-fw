#ifndef MAIN_RAM_CODE_H
#define MAIN_RAM_CODE_H

/* Places a function in SRAM. Reset_Handler copies the section there from
 * flash along with the initialized data, and the linker bridges the calls
 * to and from flash.
 *
 * The factory image runs its per-sample input and mapping arithmetic, the
 * transport queues and the clock setup this way, and this firmware keeps the
 * same set. The core runs at 144 MHz and flash is set to two wait states, so
 * speed is the likely reason for it.
 *
 * What was measured is a whole pass of the main loop with these functions in
 * SRAM, on one controller at commit 74703fe: 814.5 us on average and 944.7 us
 * at worst on the cable (45477 passes), 877.9 and 965.3 us over the receiver
 * (18708 passes). A pass has 1 ms, so there is little to spare, and the set
 * stays as it is. An image without RAM_CODE has not been measured on the
 * controller, so what the set saves is not known. Time a pass, see
 * system/pass_timing.h, before moving a function either way. */
#define RAM_CODE __attribute__((section(".ramfunc")))

#endif
