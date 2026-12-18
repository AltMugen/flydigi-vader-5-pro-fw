#include <stm32f10x_dma.h>
#include <stm32f10x_exti.h>

void usb_interrupt(void);
void motor1_half(void);
void motor1_full(void);
void motor2_half(void);
void motor2_full(void);

void NMI_Handler(void)
{
}

static volatile uint32_t r0, r1, r2, r3, r12, lr, pc, psr;

/* Save the hardware exception frame so the fault site survives in RAM. */
void capture_fault(const uint32_t *frame)
{
    r0 = frame[0];
    r1 = frame[1];
    r2 = frame[2];
    r3 = frame[3];
    r12 = frame[4];
    lr = frame[5];
    pc = frame[6];
    psr = frame[7];
    for (;;)
        ;
}

__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile (
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "b capture_fault\n");
}

void MemManage_Handler(void)
{
    for (;;)
        ;
}

void BusFault_Handler(void)
{
    for (;;)
        ;
}

void UsageFault_Handler(void)
{
    for (;;)
        ;
}

void SVC_Handler(void)
{
}

void DebugMon_Handler(void)
{
}

void PendSV_Handler(void)
{
}

void USB_LP_CAN1_RX0_IRQHandler(void)
{
    usb_interrupt();
}

void USBWakeUp_IRQHandler(void)
{
    EXTI_ClearITPendingBit(EXTI_Line18);
}

void DMA2_Channel1_IRQHandler(void)
{
    if (DMA_GetITStatus(DMA2_IT_HT1)) {
        DMA_ClearITPendingBit(DMA2_IT_HT1);
        motor1_half();
    }
    if (DMA_GetITStatus(DMA2_IT_TC1)) {
        DMA_ClearITPendingBit(DMA2_IT_TC1);
        motor1_full();
    }
}

void DMA2_Channel4_5_IRQHandler(void)
{
    if (DMA_GetITStatus(DMA2_IT_HT4)) {
        DMA_ClearITPendingBit(DMA2_IT_HT4);
        motor2_half();
    }
    if (DMA_GetITStatus(DMA2_IT_TC4)) {
        DMA_ClearITPendingBit(DMA2_IT_TC4);
        motor2_full();
    }
}
