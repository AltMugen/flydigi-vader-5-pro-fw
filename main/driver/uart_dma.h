#ifndef MAIN_UART_DMA_H
#define MAIN_UART_DMA_H

#include <stm32f10x_dma.h>
#include <stm32f10x_usart.h>
#include <stdint.h>

/* Sets a DMA channel up to move single bytes between a UART's data register
 * and a buffer: one pass over the buffer per start, at the highest priority.
 * direction is DMA_DIR_PeripheralSRC to receive and DMA_DIR_PeripheralDST to
 * send. The channel stays disabled. */
void uart_dma_init(DMA_Channel_TypeDef *channel, const USART_TypeDef *uart, uint32_t direction,
                   uint8_t *buffer, uint32_t size);

#endif
