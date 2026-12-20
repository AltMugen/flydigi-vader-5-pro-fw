#include "driver/spi.h"
#include "driver/board.h"
#include <stm32f10x_gpio.h>
#include <stm32f10x_rcc.h>
#include <stm32f10x_spi.h>

/* MH2113 has two additional configuration registers after I2SPR. */
#define SPI3_EXT1 (*(volatile uint32_t *)(SPI3_BASE + 0x24))
#define SPI3_EXT2 (*(volatile uint32_t *)(SPI3_BASE + 0x28))

/* Keep the byte transfers in the SPI polling loops. */
static inline __attribute__((always_inline)) uint8_t transfer_byte(uint8_t byte)
{
    SPI_I2S_SendData(SPI3, byte);
    while (!SPI_I2S_GetFlagStatus(SPI3, SPI_I2S_FLAG_TXE))
        ;
    while (!SPI_I2S_GetFlagStatus(SPI3, SPI_I2S_FLAG_RXNE))
        ;
    return SPI_I2S_ReceiveData(SPI3);
}

void spi_read(uint8_t *rx, uint16_t size)
{
    if (!rx)
        return;
    for (unsigned i = 0; i < size; ++i)
        rx[i] = transfer_byte(0);
}

void spi_exchange(uint8_t *data, uint16_t size)
{
    if (!data)
        return;
    for (unsigned i = 0; i < size; ++i)
        data[i] = transfer_byte(data[i]);
}

void spi_command(uint8_t *data, uint32_t size)
{
    spi_exchange(data, size);
}

void spi_read_register(const uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size)
{
    for (unsigned i = 0; i < tx_size; ++i)
        transfer_byte(tx[i]);
    for (unsigned i = 0; i < rx_size; ++i)
        rx[i] = transfer_byte(0);
}

static inline void configure_pins(void)
{
    GPIO_InitTypeDef pin;
    pin.GPIO_Pin = GPIO_Pin_3 | GPIO_Pin_4 | GPIO_Pin_5;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOB, &pin);

    pin.GPIO_Pin = GPIO_Pin_15;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOA, &pin);
    pin.GPIO_Pin = GPIO_Pin_13;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOC, &pin);
    GPIO_SetBits(GPIOB, GPIO_Pin_3 | GPIO_Pin_4 | GPIO_Pin_5);
    GPIO_SetBits(GPIOA, GPIO_Pin_15);
    GPIO_SetBits(GPIOC, GPIO_Pin_13);
}

void spi_init(void)
{
    configure_pins();
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_SPI3, ENABLE);
    SPI3_EXT1 |= 1 << 8;
    SPI3_EXT2 |= 3 << 2;

    SPI_InitTypeDef config;
    config.SPI_Direction = SPI_Direction_2Lines_FullDuplex;
    config.SPI_Mode = SPI_Mode_Master;
    config.SPI_DataSize = SPI_DataSize_8b;
    config.SPI_CPOL = SPI_CPOL_Low;
    config.SPI_CPHA = SPI_CPHA_1Edge;
    config.SPI_NSS = SPI_NSS_Soft;
    config.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_8;
    config.SPI_FirstBit = SPI_FirstBit_MSB;
    config.SPI_CRCPolynomial = 7;
    SPI_Init(SPI3, &config);
    SPI_Cmd(SPI3, ENABLE);
}

void board_spi_init(void)
{
    spi_init();
}
