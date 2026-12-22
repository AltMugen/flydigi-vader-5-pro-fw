#ifndef MAIN_RAM_CODE_H
#define MAIN_RAM_CODE_H

/* Places a function in SRAM. Reset_Handler copies the section there from
 * flash along with the initialized data, and the linker bridges the calls
 * to and from flash.
 *
 * Code in flash is slow on this chip: the core runs at 144 MHz and flash is
 * set to two wait states. The factory image runs its per-sample input and
 * mapping arithmetic, the transport queues and the clock setup from SRAM.
 * This firmware adds the functions that a pass of the main loop spends most
 * of its time in, and layout.ld adds the library's 64-bit division.
 *
 * What that saves was measured on one controller, on the cable, with images of
 * commit 7cbfe26 that differ only in where these functions run. A pass took
 * 927 us on average with the factory's set (21604 passes) and 358 us with this
 * one (33457 passes). Each run holds two long pauses, 835 and 37 ms, which add
 * 40 and 26 us to those averages. Bluetooth has not been measured with this
 * set, nor has the receiver for more than a moment.
 *
 * The functions of driver/display_bus.c stay in flash on purpose: spin() counts
 * loop passes, and the display board was only tried with the pauses that they
 * give from flash.
 *
 * SRAM is limited, see the end of .bss in the map file. Time a pass, see
 * system/pass_timing.h, before moving a function either way. */
#define RAM_CODE __attribute__((section(".ramfunc")))

#endif
