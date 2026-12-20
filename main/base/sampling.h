#ifndef MAIN_SAMPLING_H
#define MAIN_SAMPLING_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

/* What the input code reads from the board: the ADC channels, the button
 * pins, the mode switch and the motion sensor. The board's drivers provide
 * these, and a build of input on its own supplies stand-ins. */

typedef struct {
    uint32_t level[4];
} ButtonPins;

void read_axes(RawAxes *axes);
uint16_t read_battery(void);
void read_buttons(ButtonPins *pins);
SwitchPosition read_mode_switch(void);
/* Both answer whether it worked. */
bool board_imu_init(void);
bool board_imu_sample(int16_t accel[3], int16_t gyro[3]);

#endif
