#ifndef MAIN_SPI_H
#define MAIN_SPI_H

#include <stdint.h>

typedef struct {
    uint8_t port;
    void (*callback)(void);
} SpiConfig;

void spi_command(uint8_t *data, uint32_t size);
void spi_read_register(const uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size);
void spi_configure(const SpiConfig *config);
void spi_init(void);
void spi_transfer(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size);
void spi_receive(uint8_t *rx, uint16_t size, uint8_t slow);
void spi_transfer_slow(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size);

#endif
