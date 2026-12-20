#ifndef MAIN_SPI_H
#define MAIN_SPI_H

#include <stdint.h>

/* SPI3 by polling. The caller holds the chip select. */

void spi_init(void);
/* Sends zeros and stores what comes back. Does nothing without rx. */
void spi_read(uint8_t *rx, uint16_t size);
/* Replaces each byte of data with the one received while it was sent. Does
 * nothing without data. */
void spi_exchange(uint8_t *data, uint16_t size);
void spi_command(uint8_t *data, uint32_t size);
void spi_read_register(const uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size);

#endif
