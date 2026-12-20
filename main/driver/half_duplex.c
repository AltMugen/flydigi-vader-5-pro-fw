#include "base/wire.h"
#include "startup/interrupts.h"
#include "serial.h"
#include "delay.h"
#include "mh2113.h"
#include <misc.h>
#include <stm32f10x_dma.h>
#include <stm32f10x_gpio.h>
#include <string.h>

static uint8_t frame[100];
static ReceiveCallback on_receive;
static uint8_t rx[200];

static inline void receive_mode(void)
{
    USART1->CR1 |= USART_CR1_RE;
    USART1->CR1 &= ~USART_CR1_TE;
}

static inline void restart_rx(void)
{
    DMA_Cmd(DMA1_Channel5, DISABLE);
    DMA_ClearFlag(DMA1_FLAG_GL5);
    DMA1_Channel5->CMAR = (uint32_t)rx;
    DMA1_Channel5->CNDTR = sizeof rx;
    DMA_Cmd(DMA1_Channel5, ENABLE);
    USART_DMACmd(USART1, USART_DMAReq_Rx, ENABLE);
}

void uart1_init(uint32_t baud)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);

    GPIO_InitTypeDef pin;
    pin.GPIO_Pin = GPIO_Pin_9;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &pin);

    NVIC_InitTypeDef irq;
    irq.NVIC_IRQChannel = USART1_IRQn;
    irq.NVIC_IRQChannelPreemptionPriority = 5;
    irq.NVIC_IRQChannelSubPriority = 0;
    irq.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&irq);

    DMA_DeInit(DMA1_Channel5);
    DMA_InitTypeDef dma;
    dma.DMA_PeripheralBaseAddr = (uint32_t)&USART1->DR;
    dma.DMA_MemoryBaseAddr = (uint32_t)rx;
    dma.DMA_DIR = DMA_DIR_PeripheralSRC;
    dma.DMA_BufferSize = sizeof rx;
    dma.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
    dma.DMA_MemoryInc = DMA_MemoryInc_Enable;
    dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;
    dma.DMA_MemoryDataSize = DMA_MemoryDataSize_Byte;
    dma.DMA_Mode = DMA_Mode_Normal;
    dma.DMA_Priority = DMA_Priority_VeryHigh;
    dma.DMA_M2M = DMA_M2M_Disable;
    DMA_Init(DMA1_Channel5, &dma);

    USART_InitTypeDef config;
    config.USART_BaudRate = baud;
    config.USART_WordLength = USART_WordLength_8b;
    config.USART_StopBits = USART_StopBits_1;
    config.USART_Parity = USART_Parity_No;
    config.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    config.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    uart_init(USART1, &config);
    USART_HalfDuplexCmd(USART1, ENABLE);
    USART_Cmd(USART1, ENABLE);
    USART_ClearFlag(USART1, USART_FLAG_TC);
    USART_ClearFlag(USART1, USART_FLAG_IDLE);
    USART_ClearFlag(USART1, USART_FLAG_ORE);
    USART_DMACmd(USART1, USART_DMAReq_Rx, ENABLE);
    USART_ITConfig(USART1, USART_IT_IDLE, ENABLE);
    USART_ITConfig(USART1, USART_IT_ERR, ENABLE);
    restart_rx();
    receive_mode();
}

void uart1_write(const uint8_t *bytes, uint16_t size)
{
    USART1->CR1 |= USART_CR1_TE;
    USART1->CR1 &= ~USART_CR1_RE;
    delay_ms(1);
    for (unsigned i = 0; i < size; ++i) {
        USART_SendData(USART1, bytes[i]);
        while (USART_GetFlagStatus(USART1, USART_FLAG_TC) != SET)
            ;
    }
    receive_mode();
}

void uart1_set_callback(ReceiveCallback callback)
{
    on_receive = callback;
}

/* A dock frame starts with the sync bytes and the command. Its fourth byte
 * counts itself and everything after it. */
enum { LENGTH_AT = 3, DOCK_HEADER = LENGTH_AT + 1 };

/* Copies the first frame among the count bytes received into frame and
 * returns its length, or 0 when there is no complete frame. Only the first
 * pair of sync bytes is tried. */
static inline uint16_t find_dock_frame(uint16_t count)
{
    for (uint16_t i = 0; (uint16_t)(i + DOCK_HEADER) <= count; ++i) {
        if (!has_sync(rx + i))
            continue;
        uint16_t length = rx[i + LENGTH_AT] + LENGTH_AT;
        if (length > sizeof frame || (uint16_t)(i + length) > count)
            return 0;
        memcpy(frame, rx + i, length);
        return length;
    }
    return 0;
}

void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(USART1, USART_IT_IDLE) == SET) {
        (void)USART1->SR;
        (void)USART1->DR;
        uint16_t length = find_dock_frame(sizeof rx - DMA1_Channel5->CNDTR);
        if (length && on_receive)
            on_receive(frame, length);
        restart_rx();
    } else if (USART1->SR & (USART_SR_ORE | USART_SR_NE | USART_SR_FE)) {
        (void)USART1->DR;
        restart_rx();
    }
}
