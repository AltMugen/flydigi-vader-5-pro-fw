/* Flash and SRAM are outside Thumb BL range. GNU ld sorts its veneers
 * by symbol names and input section IDs, which changed in reconstruction.
 * Keep their order explicit so calls retain their original displacements. */
.syntax unified
.thumb

.macro bridge section, name, target
    .section \section, "ax", %progbits
    .balign 8
    .global \name
    .type \name, %function
    .thumb_func
\name:
    .inst.w 0xf85ff000     /* ldr.w pc, [pc, #-0] (GAS normalizes -0 to +0). */
    .word \target
    .size \name, . - \name
.endm

#define TO_RAM(name)   bridge .to_ram, name, ram_##name
#define TO_FLASH(name) bridge .to_flash, flash_##name, name
#define TO_LIB TO_FLASH
#include "bridges.inc"
