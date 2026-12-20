#ifndef MAIN_COMPANION_H
#define MAIN_COMPANION_H

#include "input/inputs.h"
#include <stdbool.h>
#include <stdint.h>

enum { CMD_INPUT = 0xee, CMD_DINPUT = 0xef };
enum { INPUT_FORGET_PEER = 4, INPUT_STICK_BITS = 6, INPUT_FULL = 0x10, INPUT_LINK_STATUS = 0xf0 };

void companion_reports_update(Inputs *inputs);
void send_pairing_request(void);
void send_resolution(void);
bool handle_companion(uint8_t *frame);

#endif
