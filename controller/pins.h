#ifndef F5_PINS_H
#define F5_PINS_H
#include "gpio.h"

/* UART to the main MCU. */
#define MAIN_MCU_TX_PIN GPIO_PA6
#define MAIN_MCU_RX_PIN GPIO_PA7
/* Held high while the radio MCU has to stay awake. A high level also ends deep sleep. */
#define WAKE_PIN GPIO_PB0
/* High selects the radio path. When it is low the USB bus state decides. */
#define RADIO_SELECT_PIN GPIO_PB6

#endif
