#ifndef MAIN_RAM_CALLS_H
#define MAIN_RAM_CALLS_H

/* Include in the implementations that run from SRAM. Reset_Handler
 * copies this section from flash along with initialized data. */
#define RAM_CODE __attribute__((section(".ramfunc")))

#endif
