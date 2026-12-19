#ifndef MAIN_COMPANION_H
#define MAIN_COMPANION_H

#include "input/inputs.h"

enum { COMPANION_COMMAND = 0xee, COMPANION_ACK = 0xef };
enum { INPUT_FULL = 0x10 };

void companion_reports_init(void);
void companion_reports_update(Inputs *inputs);
void send_status_request(void);
void send_resolution(void);
uint8_t handle_companion(uint8_t *frame);
uint8_t companion_mode(void);
uint8_t companion_power(void);
void companion_status(uint8_t charging, uint8_t power, uint8_t link);

#endif
