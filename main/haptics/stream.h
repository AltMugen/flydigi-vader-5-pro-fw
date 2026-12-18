#ifndef MAIN_HAPTICS_STREAM_H
#define MAIN_HAPTICS_STREAM_H

#include <stdint.h>

void stream_motor_packet(const uint8_t *data);
void set_stream_inputs(uint8_t lt, uint8_t rt);
void set_stream_thresholds(uint8_t lt, uint8_t rt);
void set_stream_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right);
void enable_trigger_stream(uint8_t side, uint8_t enabled);
uint8_t motor_stream_active(void);
void stream_tick(void);

#endif
