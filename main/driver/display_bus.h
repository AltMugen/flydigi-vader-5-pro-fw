#ifndef MAIN_DISPLAY_BUS_H
#define MAIN_DISPLAY_BUS_H

#include <stdbool.h>
#include <stdint.h>

/* The exchange with the display board, which shares SPI3 with the motion
 * sensor and has its chip select on PA15. Before each transfer the level of
 * MOSI tells the board whether it will be written to or read from. A
 * transfer moves at most 32 bytes each way. */

/* Writes tx in place, waits, then reads rx. */
void display_bus_transfer(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size);
/* The same with ten times the wait before the reply. */
void display_bus_transfer_slow(uint8_t *tx, uint16_t tx_size, uint8_t *rx, uint16_t rx_size);
/* Reads without writing first. slow holds the direction level for longer. */
void display_bus_receive(uint8_t *rx, uint16_t size, bool slow);

#endif
