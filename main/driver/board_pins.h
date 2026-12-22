#ifndef MAIN_BOARD_PINS_H
#define MAIN_BOARD_PINS_H

#include <stm32f10x_gpio.h>

/* Every pin the firmware uses, as a port and pin pair. The names follow
 * what the firmware does with each pin. No schematic was available. */

/* Wake-up input (WKUP). Also the first entry of the button scan. */
#define PIN_WAKE GPIOA, GPIO_Pin_0
/* Three-position mode switch. The selected position reads low. */
#define PIN_MODE_SWITCH_1 GPIOB, GPIO_Pin_14
#define PIN_MODE_SWITCH_2 GPIOB, GPIO_Pin_13
#define PIN_MODE_SWITCH_3 GPIOA, GPIO_Pin_10

/* Supply of the rest of the board. */
#define PIN_BOARD_POWER GPIOB, GPIO_Pin_12
/* High in the dongle modes, in Bluetooth on the cable, in the factory test
 * and in an update of the radio chip. Low in the other modes, in
 * DEVICE_STANDBY and in an update of this processor, although that one needs
 * the cable here. So the name is probably wrong: the levels fit the input that
 * keeps the radio chip awake, WAKE_PIN in controller/pins.h. The trace on the
 * board was not followed. */
#define PIN_USB_ROUTE GPIOB, GPIO_Pin_7
/* Two outputs that are always set as a pair, see RadioPower in driver/power_pins.h.
 * What they switch was not measured. */
#define PIN_POWER_MODE_0 GPIOC, GPIO_Pin_14
#define PIN_POWER_MODE_1 GPIOA, GPIO_Pin_14

/* Three outputs that are high while the controller works and low before the
 * processor's standby, in the boot state and while a new pairing waits for its
 * restart, see pins_active(). pins_init() raises 1 and 2, and pwm_init()
 * raises 0 as its last step, once the motors are off, so 0 may enable their
 * drivers. What each one switches was not measured. */
#define PIN_STANDBY_0 GPIOC, GPIO_Pin_15
#define PIN_STANDBY_1 GPIOB, GPIO_Pin_2
#define PIN_STANDBY_2 GPIOA, GPIO_Pin_13

/* SPI3, shared by the display board and the motion sensor. Each has its own
 * chip select, low while selected. Before a transfer with the display board
 * MOSI is driven as a plain output to signal the direction. */
#define PIN_SPI_SCK    GPIOB, GPIO_Pin_3
#define PIN_SPI_MISO   GPIOB, GPIO_Pin_4
#define PIN_SPI_MOSI   GPIOB, GPIO_Pin_5
#define PIN_DISPLAY_CS GPIOA, GPIO_Pin_15
#define PIN_IMU_CS     GPIOC, GPIO_Pin_13

/* Analog inputs: the two sticks, the two triggers and the battery. */
#define PIN_STICK_LEFT_X  GPIOA, GPIO_Pin_2
#define PIN_STICK_LEFT_Y  GPIOA, GPIO_Pin_6
#define PIN_STICK_RIGHT_X GPIOA, GPIO_Pin_7
#define PIN_STICK_RIGHT_Y GPIOA, GPIO_Pin_4
#define PIN_TRIGGER_LEFT  GPIOA, GPIO_Pin_3
#define PIN_TRIGGER_RIGHT GPIOB, GPIO_Pin_1
#define PIN_BATTERY       GPIOA, GPIO_Pin_5

/* Motor outputs. The trigger motors are on TIM4 channels 3 and 1, the grip
 * motors on TIM1 channel 1 and the complementary output of channel 3. */
#define PIN_TRIGGER_MOTOR_LEFT  GPIOB, GPIO_Pin_8
#define PIN_TRIGGER_MOTOR_RIGHT GPIOB, GPIO_Pin_6
#define PIN_GRIP_MOTOR_LEFT     GPIOA, GPIO_Pin_8
#define PIN_GRIP_MOTOR_RIGHT    GPIOB, GPIO_Pin_15

/* USART3 to the radio chip. */
#define PIN_RADIO_TX GPIOB, GPIO_Pin_10
#define PIN_RADIO_RX GPIOB, GPIO_Pin_11
/* USART1 to the dock, half duplex on the one pin. */
#define PIN_DOCK_UART GPIOA, GPIO_Pin_9

/* USB device port. */
#define PIN_USB_DM GPIOA, GPIO_Pin_11
#define PIN_USB_DP GPIOA, GPIO_Pin_12

#endif
