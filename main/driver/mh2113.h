#ifndef MAIN_MH2113_H
#define MAIN_MH2113_H

#include <stm32f10x_rcc.h>
#include <stm32f10x_tim.h>
#include <stm32f10x_usart.h>

/* The device shares the STM32F10x XL peripheral layout. These functions
 * handle differences in the clock tree, timers and baud rate generator. */
uint32_t MH_RCC_PLLConfig(uint32_t source, uint32_t multiplier, uint8_t latency);
void configure_clocks(void);
void usb_clock_config(uint32_t divider);
void adc_clock_config(uint32_t divider);
void clock_frequencies(RCC_ClocksTypeDef *clocks);
void timer_base_init(TIM_TypeDef *timer, const TIM_TimeBaseInitTypeDef *config);
void timer_oc1_init(TIM_TypeDef *timer, const TIM_OCInitTypeDef *config);
void uart_init(USART_TypeDef *uart, const USART_InitTypeDef *config);
void aux_disable(void);
void aux_clock(FunctionalState state);

#endif
