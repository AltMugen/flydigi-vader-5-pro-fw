#ifndef MAIN_BOARD_PINS_H
#define MAIN_BOARD_PINS_H

#include <stm32f10x_gpio.h>

/* Control pins of the board as a port and pin pair. The names follow what
 * the firmware does with each pin. No schematic was available. */

/* Wake-up input (WKUP). Also the first entry of the button scan. */
#define PIN_WAKE            GPIOA, GPIO_Pin_0
/* Three-position mode switch. The selected position reads low. */
#define PIN_MODE_SWITCH_1   GPIOB, GPIO_Pin_14
#define PIN_MODE_SWITCH_2   GPIOB, GPIO_Pin_13
#define PIN_MODE_SWITCH_3   GPIOA, GPIO_Pin_10

/* Supply of the rest of the board. */
#define PIN_BOARD_POWER     GPIOB, GPIO_Pin_12
/* High connects the USB cable to this processor instead of the radio chip. */
#define PIN_USB_ROUTE       GPIOB, GPIO_Pin_7
/* Two outputs that together select the power mode of the radio chip. */
#define PIN_POWER_MODE_0    GPIOC, GPIO_Pin_14
#define PIN_POWER_MODE_1    GPIOA, GPIO_Pin_14

/* Three outputs that are low while the controller runs and high in the
 * sleep and idle states. What each one switches is not known. */
#define PIN_STANDBY_0       GPIOC, GPIO_Pin_15
#define PIN_STANDBY_1       GPIOB, GPIO_Pin_2
#define PIN_STANDBY_2       GPIOA, GPIO_Pin_13

#endif
