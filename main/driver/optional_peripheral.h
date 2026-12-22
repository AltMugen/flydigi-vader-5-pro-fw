#ifndef MAIN_OPTIONAL_PERIPHERAL_H
#define MAIN_OPTIONAL_PERIPHERAL_H

#include <stdbool.h>
#include <stdint.h>

bool send_indication(uint8_t code);
bool indication_available(const void *frame);
uint8_t peripheral_status(void);

#endif
