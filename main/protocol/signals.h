#ifndef MAIN_SIGNALS_H
#define MAIN_SIGNALS_H

#include <stdint.h>

void signal_pairing(void);
void signal_connected(void);
void signal_menu_home(void);
void signal_factory_result(uint8_t status, uint8_t error, uint8_t coverage,
                           uint8_t centered_axes, uint8_t gyro_ready);
void signal_reset(uint8_t mask);
void process_signals(void);

#endif
