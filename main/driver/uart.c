/* USART_Init of the peripheral library with a different baud rate divider.
 * The library multiplies the bus clock by 25 first, which overflows 32 bits
 * above 171 MHz. This one divides the clock and the baud rate by 100 before,
 * so the divider can differ from the library's in the last fraction step. */
#include "driver/uart.h"
#include <stm32f10x_rcc.h>

void uart_init(USART_TypeDef *uart, const USART_InitTypeDef *config)
{
    if (config->USART_HardwareFlowControl != USART_HardwareFlowControl_None)
        assert_param(IS_USART_123_PERIPH(uart));

    uint32_t control = uart->CR2;
    control &= (uint16_t)~USART_CR2_STOP;
    control |= config->USART_StopBits;
    uart->CR2 = control;
    control = uart->CR1;
    control &=
        (uint16_t)~(USART_CR1_M | USART_CR1_PCE | USART_CR1_PS | USART_CR1_TE | USART_CR1_RE);
    control |= (uint32_t)config->USART_WordLength | config->USART_Parity | config->USART_Mode;
    uart->CR1 = control;
    control = uart->CR3;
    control &= (uint16_t)~(USART_CR3_RTSE | USART_CR3_CTSE);
    control |= config->USART_HardwareFlowControl;
    uart->CR3 = control;

    RCC_ClocksTypeDef clocks;
    RCC_GetClocksFreq(&clocks);

    /* Scale both operands before multiplying the bus rate by 25. */
    uint32_t clock = uart == USART1 ? clocks.PCLK2_Frequency / 100 : clocks.PCLK1_Frequency / 100;
    uint32_t baud = config->USART_BaudRate / 100;
    uint32_t div;
    if (uart->CR1 & USART_CR1_OVER8)
        div = (25 * clock) / (2 * baud);
    else
        div = (25 * clock) / (4 * baud);
    uint32_t brr = (div / 100) << 4;
    uint32_t fraction = div - 100 * (brr >> 4);
    if (uart->CR1 & USART_CR1_OVER8)
        brr |= ((fraction * 8 + 50) / 100) & 7;
    else
        brr |= ((fraction * 16 + 50) / 100) & 15;
    uart->BRR = brr;
}
