#ifndef MAIN_HAPTICS_MOTOR_STREAM_H
#define MAIN_HAPTICS_MOTOR_STREAM_H

#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

/* Plays a host's motor stream packet: a flags byte and eight groups of three
 * samples. The trigger samples are queued for the sides that are enabled and
 * that the flags name. The grip samples are not played. */
void motor_stream_play(const uint8_t *data);
/* The triggers' travel, which silences a side below its threshold and
 * attenuates it near the end stop. */
void motor_stream_set_inputs(uint8_t lt, uint8_t rt);
void motor_stream_set_thresholds(uint8_t lt, uint8_t rt);
/* left and right are kept from the factory image, unused: the gains of a grip
 * stream, which this firmware does not have. */
void motor_stream_set_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right);
/* Whether a side takes the stream: its channel is in TRIGGER_STREAM. */
void motor_stream_enable(Side side, bool enabled);
/* True from a packet until 50 ms pass without one. */
bool motor_stream_active(void);
/* Ends the stream when its packets have stopped. Once per pass. */
void motor_stream_tick(void);

#endif
