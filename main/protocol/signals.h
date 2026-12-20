#ifndef MAIN_SIGNALS_H
#define MAIN_SIGNALS_H

#include "input/calibration.h"
#include <stdbool.h>
#include <stdint.h>

void signal_pairing(void);
void signal_connected(void);
void signal_menu_home(void);
/* The outcome of a factory calibration, with the arguments of
 * calibration_factory_result(). */
void signal_factory_result(FactoryStatus status, uint8_t error, uint8_t covered,
                           uint8_t centered_axes, bool gyro_ok);
void process_signals(void);

#endif
