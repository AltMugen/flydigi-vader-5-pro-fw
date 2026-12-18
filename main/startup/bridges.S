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
bridge filter_axes, ram_filter_axes
bridge correct_radius, ram_correct_radius

.section .to_ram_queue_push, "ax", %progbits
.balign 4
bridge queue_push, ram_queue_push
bridge configure_clocks, ram_clock_init
bridge queue_pop, ram_queue_pop
bridge queue_peek, ram_queue_peek
bridge transform_axes, ram_transform_axes
bridge merge_actions, ram_merge_actions
bridge eval_curve, ram_eval_curve

.section .to_flash_flash_divide, "ax", %progbits
.balign 4
bridge flash_divide, __aeabi_ldivmod

.section .to_flash_flash_memcpy, "ax", %progbits
.balign 4
bridge flash_memcpy, memcpy
