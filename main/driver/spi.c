#include "spi.h"
#include "board.h"
#include <stm32f10x_gpio.h>
#include <stm32f10x_rcc.h>
#include <stm32f10x_spi.h>
#include <stdbool.h>

/* MH2113 has two additional configuration registers after I2SPR. */
#define SPI3_EXT1 (*(volatile uint32_t *)(SPI3_BASE + 0x24))
#define SPI3_EXT2 (*(volatile uint32_t *)(SPI3_BASE + 0x28))

static void (*volatile complete)(void);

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

static void spi_read(uint8_t *rx, uint16_t size)
{
    if (!rx)
        return;
    for (unsigned i = 0; i < size; ++i)
        rx[i] = transfer_byte(0);
}

static void spi_exchange(uint8_t *data, uint16_t size)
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

void spi_configure(const SpiConfig *config)
{
    complete = config->callback;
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

enum { MAX_TRANSFER = 32 };

/* Waits between the steps of a transfer, in passes of spin()'s loop. The
 * lengths are the factory image's. They are the timing that the other side
 * sees, so they are not to be changed without a run on the controller. */
enum {
    /* How long the direction stays on MOSI under chip select. */
    WRITE_SETUP_SPINS = 1900,
    READ_SETUP_SPINS = 650,
    READ_SETUP_SLOW_SPINS = 1900,
    PIN_RETURN_SPINS = 100,  /* After MOSI goes back to the SPI block. */
    TURNAROUND_SPINS = 5000, /* Last byte sent to first byte of the reply. */
    TURNAROUND_SLOW_SPINS = 50000,
};

/* The counter is volatile so that the loop survives optimization. */
static inline __attribute__((always_inline)) void spin(uint32_t passes)
{
    volatile uint32_t wait = passes;
    while (wait--)
        ;
}

static inline void begin_transfer(bool read, uint32_t setup_spins)
{
    GPIO_InitTypeDef pin;

    /* Signal the direction on MOSI before asserting chip select. */
    pin.GPIO_Pin = GPIO_Pin_5;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOB, &pin);
    if (read)
        GPIO_SetBits(GPIOB, GPIO_Pin_5);
    else
        GPIO_ResetBits(GPIOB, GPIO_Pin_5);
    GPIOA->ODR &= ~GPIO_Pin_15;
    spin(setup_spins);

    pin.GPIO_Pin = GPIO_Pin_5;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOB, &pin);
    spin(PIN_RETURN_SPINS);
}

static inline void exchange(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size,
                            uint32_t turnaround_spins)
{
    begin_transfer(false, WRITE_SETUP_SPINS);
    if (tx_size > MAX_TRANSFER)
        tx_size = MAX_TRANSFER;
    spi_exchange(tx, tx_size);
    spin(turnaround_spins);
    if (rx_size > MAX_TRANSFER)
        rx_size = MAX_TRANSFER;
    spi_read(rx, rx_size);
    GPIOA->ODR |= GPIO_Pin_15;
}

void spi_transfer(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size)
{
    exchange(tx, tx_size, rx, rx_size, TURNAROUND_SPINS);
}

void spi_receive(uint8_t *rx, uint16_t size, uint8_t slow)
{
    begin_transfer(true, slow == 0 ? READ_SETUP_SPINS : READ_SETUP_SLOW_SPINS);
    if (size > MAX_TRANSFER)
        size = MAX_TRANSFER;
    spi_read(rx, size);
    GPIOA->ODR |= GPIO_Pin_15;
}

void spi_transfer_slow(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size)
{
    exchange(tx, tx_size, rx, rx_size, TURNAROUND_SLOW_SPINS);
}

static void spi_complete(void) {}

void board_spi_init(void)
{
    SpiConfig config;
    config.callback = spi_complete;
    spi_configure(&config);
    spi_init();
}
