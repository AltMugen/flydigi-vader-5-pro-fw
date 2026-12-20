#include "startup/interrupts.h"
#include "serial.h"
#include "mh2113.h"
#include "protocol/command.h"
#include <misc.h>
#include <stm32f10x_dma.h>
#include <stm32f10x_gpio.h>
#include <string.h>

static uint8_t rx[100];
static ReceiveCallback on_receive;

static inline void restart_rx(void)
{
    memset(rx, 0, sizeof rx);
    DMA_Cmd(DMA1_Channel3, DISABLE);
    DMA1_Channel3->CNDTR = sizeof rx;
    DMA1_Channel3->CMAR = (uint32_t)rx;
    DMA_Cmd(DMA1_Channel3, ENABLE);
}

void uart3_init(uint32_t baud)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);

    GPIO_InitTypeDef pin;
    pin.GPIO_Pin = GPIO_Pin_10;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOB, &pin);
    pin.GPIO_Pin = GPIO_Pin_11;
    pin.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOB, &pin);

    USART_InitTypeDef config;
    config.USART_BaudRate = baud;
    config.USART_WordLength = USART_WordLength_8b;
    config.USART_StopBits = USART_StopBits_1;
    config.USART_Parity = USART_Parity_No;
    config.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    config.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;

    DMA_Cmd(DMA1_Channel2, DISABLE);
    DMA_Cmd(DMA1_Channel3, DISABLE);
    DMA_DeInit(DMA1_Channel2);
    DMA_DeInit(DMA1_Channel3);

    DMA_InitTypeDef dma;
    dma.DMA_PeripheralBaseAddr = (uint32_t)&USART3->DR;
    dma.DMA_MemoryBaseAddr = 0;
    dma.DMA_DIR = DMA_DIR_PeripheralDST;
    dma.DMA_BufferSize = 0;
    dma.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
    dma.DMA_MemoryInc = DMA_MemoryInc_Enable;
    dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;
    dma.DMA_MemoryDataSize = DMA_MemoryDataSize_Byte;
    dma.DMA_Mode = DMA_Mode_Normal;
    dma.DMA_Priority = DMA_Priority_VeryHigh;
    dma.DMA_M2M = DMA_M2M_Disable;
    DMA_Init(DMA1_Channel2, &dma);
    dma.DMA_DIR = DMA_DIR_PeripheralSRC;
    DMA_Init(DMA1_Channel3, &dma);

    NVIC_InitTypeDef irq;
    irq.NVIC_IRQChannel = USART3_IRQn;
    irq.NVIC_IRQChannelPreemptionPriority = 0;
    irq.NVIC_IRQChannelSubPriority = 0;
    irq.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&irq);

    USART_DMACmd(USART3, USART_DMAReq_Tx, ENABLE);
    USART_DMACmd(USART3, USART_DMAReq_Rx, ENABLE);
    USART_ITConfig(USART3, USART_IT_IDLE, ENABLE);
    uart_init(USART3, &config);
    USART_Cmd(USART3, ENABLE);
    restart_rx();
}

void debug_putc(uint8_t byte)
{
}

/* USART3 always transmits one complete report, independent of size. */
void uart3_write(const uint8_t *bytes, uint16_t size, void (*callback)(void))
{
    DMA_Cmd(DMA1_Channel2, DISABLE);
    DMA_ClearFlag(DMA1_FLAG_TC2);
    DMA1_Channel2->CNDTR = REPORT_SIZE;
    DMA1_Channel2->CMAR = (uint32_t)bytes;
    DMA_Cmd(DMA1_Channel2, ENABLE);
    if (callback)
        callback();
}

void uart3_set_callback(ReceiveCallback callback)
{
    on_receive = callback;
}

static inline int find_header(void)
{
    for (uint16_t i = 0; i < sizeof rx - REPORT_SIZE; ++i) {
        if (rx[i] == 0x5a && rx[i + 1] == 0xa5)
            return i;
    }
    return -1;
}

void USART3_IRQHandler(void)
{
    if (USART_GetFlagStatus(USART3, USART_FLAG_IDLE) == SET) {
        (void)USART3->DR;
        int i = find_header();
        if (i >= 0 && on_receive)
            on_receive(rx + i, REPORT_SIZE);
        restart_rx();
    }
}
