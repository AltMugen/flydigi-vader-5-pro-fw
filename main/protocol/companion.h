#ifndef MAIN_COMPANION_H
#define MAIN_COMPANION_H

#include <stdint.h>

enum { COMPANION_COMMAND = 0xee, COMPANION_ACK = 0xef };

void send_status_request(void);
void send_resolution(void);
uint8_t handle_companion(uint8_t *frame);
uint8_t companion_mode(void);

#endif
