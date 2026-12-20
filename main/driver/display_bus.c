#include "driver/display_bus.h"
#include "driver/spi.h"
#include <stm32f10x_gpio.h>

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

void display_bus_transfer(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size)
{
    exchange(tx, tx_size, rx, rx_size, TURNAROUND_SPINS);
}

void display_bus_receive(uint8_t *rx, uint16_t size, bool slow)
{
    begin_transfer(true, slow ? READ_SETUP_SLOW_SPINS : READ_SETUP_SPINS);
    if (size > MAX_TRANSFER)
        size = MAX_TRANSFER;
    spi_read(rx, size);
    GPIOA->ODR |= GPIO_Pin_15;
}

void display_bus_transfer_slow(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size)
{
    exchange(tx, tx_size, rx, rx_size, TURNAROUND_SLOW_SPINS);
}
