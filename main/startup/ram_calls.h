#ifndef MAIN_RAM_CALLS_H
#define MAIN_RAM_CALLS_H

/* libgcc lives in flash, beyond the range of a Thumb call from SRAM.
 * Route the compiler's division helper through its SRAM veneer. */
__asm__(".set __aeabi_ldivmod, flash_divide");

#endif
