#ifndef MAIN_BOARD_PORT_H
#define MAIN_BOARD_PORT_H

#include <stdint.h>

/* The two serial lines as the application uses them: the link to the radio
 * chip and the one to the dock. The drivers know neither the rates nor who
 * takes the frames; this file tells them. */

/* Starts both lines. Frames from the radio chip go to receive_frame() from
 * here on; dock_serial_init() sets the receiver of the dock's later. */
void serial_init(void);
/* Sends one frame to the radio chip. */
void serial_write(const uint8_t *bytes, uint32_t size);
/* Sends a frame to the dock and waits until it is out. */
void serial_write_half_duplex(const uint8_t *bytes, uint32_t size);

#endif
