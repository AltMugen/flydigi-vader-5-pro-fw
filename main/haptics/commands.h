#ifndef MAIN_HAPTIC_COMMANDS_H
#define MAIN_HAPTIC_COMMANDS_H

#include "haptics/channels.h"
#include <stdbool.h>
#include <stdint.h>

/* Command 0x53: an area, a channel, a mode and the mode's parameters. */
HapticStatus motor_control(const uint8_t *data, uint8_t size);
/* Command 0x57: a packet for motor_stream_play(), counted either way and
 * played when its flags say that it carries samples. */
void timed_motor(const uint8_t *data);
bool motor_playing(void);

#endif
