#ifndef MAIN_HAPTICS_ENGINE_H
#define MAIN_HAPTICS_ENGINE_H

#include "input/inputs.h"
#include <stdbool.h>

enum { HAPTIC_LEFT, HAPTIC_RIGHT, HAPTIC_BOTH, HAPTIC_GRIP = 0x10 };
enum { UPDATE_TRIGGERS = 1, UPDATE_GRIPS = 2, UPDATE_ALL = 0xff };

void haptics_init(void);
/* active: a host is using the controller. Without one nothing plays and a
 * pulse that was running or requested is dropped. */
void haptics_update(Inputs *inputs, uint32_t elapsed, bool active);
int set_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters, uint8_t size);
int override_effect(uint8_t channel, uint8_t mode, const uint8_t *parameters, uint8_t size);
uint32_t trigger_mode(uint8_t side);
uint32_t grip_mode(uint8_t side);
uint32_t trigger_threshold(uint8_t side);

void test_grips(uint8_t left, uint8_t right);
uint8_t has_grip_stream(void);
void reset_stream_inputs(void);
void test_stream_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right);
void stop_test_motors(void);

void cancel_pulse(void);
void start_pulse(uint16_t on, uint16_t off, uint8_t left, uint8_t right, uint8_t repeat);
void start_long_pulse(void);
void start_short_pulse(void);
uint8_t pulse_locked(void);
void reload_effects(uint8_t group);
void process_pulses(void);

#endif
