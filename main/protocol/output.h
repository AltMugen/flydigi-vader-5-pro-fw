#ifndef MAIN_OUTPUT_H
#define MAIN_OUTPUT_H

#include <stdint.h>

void set_output(uint8_t left, uint8_t right);
void clear_output(void);
uint8_t third_party_active(void);
uint8_t dinput_due(void);
void revoke_control(void);
void control_tick(void);
uint8_t control_notice(uint8_t *reply);
void apply_rumble(const uint8_t *frame);

#endif
