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

.section .to_flash_flash_RCC_HSICmd, "ax", %progbits
.balign 4
bridge flash_RCC_HSICmd, RCC_HSICmd

.section .to_flash_flash_RCC_DeInit, "ax", %progbits
.balign 4
bridge flash_RCC_DeInit, RCC_DeInit
bridge flash_profile_end, profile_end

.section .to_flash_flash_divide, "ax", %progbits
.balign 4
bridge flash_divide, __aeabi_ldivmod

.section .to_flash_flash_MH_RCC_PLLConfig, "ax", %progbits
.balign 4
bridge flash_MH_RCC_PLLConfig, MH_RCC_PLLConfig

.section .to_flash_flash_FLASH_SetLatency, "ax", %progbits
.balign 4
bridge flash_FLASH_SetLatency, FLASH_SetLatency
bridge flash_RCC_PLLCmd, RCC_PLLCmd
bridge flash_RCC_PCLK2Config, RCC_PCLK2Config
bridge flash_RCC_LSICmd, RCC_LSICmd

.section .to_flash_flash_RCC_SYSCLKConfig, "ax", %progbits
.balign 4
bridge flash_RCC_SYSCLKConfig, RCC_SYSCLKConfig

.section .to_flash_flash_profile_begin, "ax", %progbits
.balign 4
bridge flash_profile_begin, profile_begin
bridge flash_filter_mouse, filter_mouse

.section .to_flash_flash_RCC_GetFlagStatus, "ax", %progbits
.balign 4
bridge flash_RCC_GetFlagStatus, RCC_GetFlagStatus
bridge flash_mouse_delta, mouse_delta
bridge flash_RCC_PCLK1Config, RCC_PCLK1Config

.section .to_flash_flash_RCC_HCLKConfig, "ax", %progbits
.balign 4
bridge flash_RCC_HCLKConfig, RCC_HCLKConfig

.section .to_flash_flash_memcpy, "ax", %progbits
.balign 4
bridge flash_memcpy, memcpy

.section .to_flash_flash_RCC_HSEConfig, "ax", %progbits
.balign 4
bridge flash_RCC_HSEConfig, RCC_HSEConfig
