#ifndef MAIN_RAM_CALLS_H
#define MAIN_RAM_CALLS_H

/* Include in the implementations that run from SRAM. Reset_Handler
 * copies this section from flash along with initialized data. */
#define RAM_CODE __attribute__((section(".ramfunc")))

/* Calls within SRAM go directly to the implementation. Route calls to
 * flash through the local veneers in bridges.S. GCC emits some library
 * calls without a C declaration, so those need assembler aliases. */
#define RENAME(symbols) _Pragma(#symbols)
#define TO_RAM(name)    RENAME(redefine_extname name ram_##name)
#define TO_FLASH(name)  RENAME(redefine_extname name flash_##name)
#define TO_LIB(name)    __asm__(".set " #name ", flash_" #name);
#include "bridges.inc"
#undef TO_LIB
#undef TO_FLASH
#undef TO_RAM
#undef RENAME

#endif
