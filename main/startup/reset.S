/* Cortex-M reset code. The first region in SRAM includes executable code. */
.syntax unified
.thumb

.section .text.Reset_Handler, "ax", %progbits
.global Reset_Handler
.type Reset_Handler, %function
Reset_Handler:
    /* The boot code loads the stack pointer from the vector table and then
     * pops two words from it, so it arrives here eight bytes too high. */
    ldr     sp, =_estack
    movs    r1, #0
    b       .Lcopy_test
.Lcopy:
    ldr     r3, =_sidata
    ldr     r3, [r3, r1]
    str     r3, [r0, r1]
    adds    r1, #4
.Lcopy_test:
    ldr     r0, =_sdata
    ldr     r3, =_edata
    adds    r2, r0, r1
    cmp     r2, r3
    blo     .Lcopy

    ldr     r2, =_sbss
    b       .Lclear_test
.Lclear:
    movs    r3, #0
    str     r3, [r2], #4
.Lclear_test:
    ldr     r3, =_ebss
    cmp     r2, r3
    blo     .Lclear

    bl      SystemInit
    bl      main
    bx      lr
.size Reset_Handler, . - Reset_Handler
.ltorg

.type Default_Handler, %function
Default_Handler:
    b       Default_Handler
.size Default_Handler, . - Default_Handler
.balign 4, 0

.section .isr_vector, "ax", %progbits
.balign 4
.global vectors
vectors:
    .word _estack, Reset_Handler, NMI_Handler, HardFault_Handler
    .word MemManage_Handler, BusFault_Handler, UsageFault_Handler
    .space 4 * 4
    .word SVC_Handler, DebugMon_Handler, 0, PendSV_Handler, Default_Handler

.macro unused count
    .rept \count
    .word Default_Handler
    .endr
.endm

    unused 20
    .word USB_LP_CAN1_RX0_IRQHandler
    unused 7
    .word TIM2_IRQHandler, TIM3_IRQHandler
    unused 7
    .word USART1_IRQHandler, Default_Handler, USART3_IRQHandler
    unused 2
    .word USBWakeUp_IRQHandler
    unused 7
    .word TIM5_IRQHandler
    unused 3
    .word TIM6_IRQHandler, TIM7_IRQHandler
    unused 4
    .space 8 * 4
    unused 3

/* The alternate flash entry dispatches through the reset vector. */
.org 0x1e0
.global Boot_Entry
.type Boot_Entry, %function
.thumb_func
Boot_Entry:
    ldr.w pc, vectors + 4
.size Boot_Entry, . - Boot_Entry
