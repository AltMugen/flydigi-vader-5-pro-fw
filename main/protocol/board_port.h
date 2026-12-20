#ifndef MAIN_BOARD_PORT_H
#define MAIN_BOARD_PORT_H

#include <stdint.h>

/* The two serial lines as the application uses them: the link to the radio
 * chip and the one to the dock. The drivers know neither the rates nor who
 * takes the frames; this file tells them. */

/* Starts both lines. Frames from the radio chip go to receive_frame() from
 * here on; dock_serial_init() sets the receiver of the dock's later. */
void serial_init(void);
/* Sends one frame to the radio chip. port and flags are kept from the
 * factory image, unused. */
void serial_write(uint8_t port, const uint8_t *bytes, uint32_t size, uint8_t flags);
/* Sends a frame to the dock and waits until it is out. flags is kept from
 * the factory image, unused. */
void serial_write_half_duplex(const uint8_t *bytes, uint32_t size, uint8_t flags);

#endif
