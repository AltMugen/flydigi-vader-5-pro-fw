#include "driver/uart_dma.h"

/* The DMA channel writes through buffer when it receives. */
// NOLINTBEGIN(readability-non-const-parameter)
void uart_dma_init(DMA_Channel_TypeDef *channel, const USART_TypeDef *uart, uint32_t direction,
                   uint8_t *buffer, uint32_t size)
// NOLINTEND(readability-non-const-parameter)
{
    DMA_InitTypeDef dma;
    dma.DMA_PeripheralBaseAddr = (uint32_t)&uart->DR;
    dma.DMA_MemoryBaseAddr = (uint32_t)buffer;
    dma.DMA_DIR = direction;
    dma.DMA_BufferSize = size;
    dma.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
    dma.DMA_MemoryInc = DMA_MemoryInc_Enable;
    dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;
    dma.DMA_MemoryDataSize = DMA_MemoryDataSize_Byte;
    dma.DMA_Mode = DMA_Mode_Normal;
    dma.DMA_Priority = DMA_Priority_VeryHigh;
    dma.DMA_M2M = DMA_M2M_Disable;
    DMA_Init(channel, &dma);
}
