#ifndef MAIN_UART_H
#define MAIN_UART_H

#include <stm32f10x_usart.h>

/* Stands in for USART_Init of the peripheral library: the baud rate divider
 * is computed for the MH2113's bus clocks. */
void uart_init(USART_TypeDef *uart, const USART_InitTypeDef *config);

#endif
