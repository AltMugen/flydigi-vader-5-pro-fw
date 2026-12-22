#include "driver/link_uart.h"
#include "base/ram_code.h"
#include "base/wire.h"
#include "driver/irq.h"
#include "driver/uart.h"
#include "driver/uart_dma.h"
#include "startup/interrupts.h"
#include <stm32f10x_dma.h>
#include <stm32f10x_gpio.h>
#include <stm32f10x_rcc.h>
#include <string.h>

/* rx is what the DMA channel fills between two idle lines; the interrupt
 * reads it and clears it. on_receive is set once, when the app starts. tx is
 * the frame that the other channel sends; uart3_write() writes it while that
 * channel is off. The transport test writes to rx as the first field. */
static struct {
    uint8_t rx[100];
    LinkReceiveCallback on_receive;
    uint8_t tx[REPORT_SIZE];
} link;

static inline void restart_rx(void)
{
    memset(link.rx, 0, sizeof link.rx);
    DMA_Cmd(DMA1_Channel3, DISABLE);
    DMA1_Channel3->CNDTR = sizeof link.rx;
    DMA1_Channel3->CMAR = (uint32_t)link.rx;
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

    /* uart3_write() and restart_rx() give the channels their buffers. */
    uart_dma_init(DMA1_Channel2, USART3, DMA_DIR_PeripheralDST, NULL, 0);
    uart_dma_init(DMA1_Channel3, USART3, DMA_DIR_PeripheralSRC, NULL, 0);

    irq_enable(USART3_IRQn, IRQ_PRIORITY_LINK_UART);

    USART_DMACmd(USART3, USART_DMAReq_Tx, ENABLE);
    USART_DMACmd(USART3, USART_DMAReq_Rx, ENABLE);
    USART_ITConfig(USART3, USART_IT_IDLE, ENABLE);
    uart_init(USART3, &config);
    USART_Cmd(USART3, ENABLE);
    restart_rx();
}

/* USART3 always transmits one complete report, independent of size. The DMA
 * channel reads the copy in link.tx, and only while it is enabled. */
RAM_CODE void uart3_write(const uint8_t *bytes, uint16_t size, void (*callback)(void))
{
    DMA_Cmd(DMA1_Channel2, DISABLE);
    memcpy(link.tx, bytes, sizeof link.tx);
    DMA_ClearFlag(DMA1_FLAG_TC2);
    DMA1_Channel2->CNDTR = REPORT_SIZE;
    DMA1_Channel2->CMAR = (uint32_t)link.tx;
    DMA_Cmd(DMA1_Channel2, ENABLE);
    if (callback)
        callback();
}

void uart3_set_callback(LinkReceiveCallback callback)
{
    link.on_receive = callback;
}

static inline int find_header(void)
{
    for (uint16_t i = 0; i < sizeof link.rx - REPORT_SIZE; ++i) {
        if (has_sync(link.rx + i))
            return i;
    }
    return -1;
}

void USART3_IRQHandler(void)
{
    if (USART_GetFlagStatus(USART3, USART_FLAG_IDLE) == SET) {
        (void)USART3->DR;
        int i = find_header();
        if (i >= 0 && link.on_receive)
            link.on_receive(link.rx + i, REPORT_SIZE);
        restart_rx();
    }
}
