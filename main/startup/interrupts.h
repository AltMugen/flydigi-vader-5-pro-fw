#ifndef MAIN_INTERRUPTS_H
#define MAIN_INTERRUPTS_H

#include <stdint.h>

/* Handlers named in the vector table of reset.S. */
void NMI_Handler(void);
void HardFault_Handler(void);
/* HardFault_Handler passes the exception frame of the stack in use. */
void capture_fault(const uint32_t *frame);
void MemManage_Handler(void);
void BusFault_Handler(void);
void UsageFault_Handler(void);
void SVC_Handler(void);
void DebugMon_Handler(void);
void PendSV_Handler(void);
void USB_LP_CAN1_RX0_IRQHandler(void);
void USBWakeUp_IRQHandler(void);
void TIM2_IRQHandler(void);
void TIM3_IRQHandler(void);
void TIM5_IRQHandler(void);
void TIM6_IRQHandler(void);
void TIM7_IRQHandler(void);
void USART1_IRQHandler(void);
void USART3_IRQHandler(void);
void DMA2_Channel1_IRQHandler(void);
void DMA2_Channel4_5_IRQHandler(void);

#endif
