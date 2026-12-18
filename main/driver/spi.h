#ifndef MAIN_SPI_H
#define MAIN_SPI_H

#include <stdint.h>

typedef struct {
    uint8_t port;
    void (*callback)(void);
} SpiConfig;

void spi_configure(const SpiConfig *config);
void spi_init(void);
void spi_transfer(uint8_t *tx, uint32_t tx_size, uint8_t *rx, uint32_t rx_size);
void spi_receive(uint8_t *rx, uint32_t size, uint8_t slow);
void spi_transfer_slow(uint8_t *tx, uint32_t tx_size, uint8_t *rx, uint32_t rx_size);

#endif
