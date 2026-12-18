/* The two code regions are outside Thumb BL range. Keep one shared
 * far branch per destination, in the order used by the factory linker. */
.syntax unified
.thumb

.macro bridge name, target
    .global \name
    .type \name, %function
    .thumb_func
\name:
    .inst.w 0xf85ff000     /* ldr.w pc, [pc, #-0] (GAS normalizes -0 to +0). */
    .word \target
    .size \name, . - \name
.endm

.section .to_ram_queue_count, "ax", %progbits
.balign 4
bridge queue_count, ram_queue_count

.section .to_ram_queue_push, "ax", %progbits
.balign 4
bridge queue_push, ram_queue_push

.section .to_ram_queue_pop, "ax", %progbits
.balign 4
bridge queue_pop, ram_queue_pop
bridge queue_peek, ram_queue_peek

.section .to_flash, "ax", %progbits
.balign 4
bridge flash_memcpy, memcpy
