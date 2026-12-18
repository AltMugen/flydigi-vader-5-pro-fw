#ifndef MAIN_FACTORY_COMMANDS_H
#define MAIN_FACTORY_COMMANDS_H

#include <stdint.h>

uint8_t raw_axes_enabled(void);
void set_raw_axes(uint8_t enabled);
void send_model_result(void);

#endif
