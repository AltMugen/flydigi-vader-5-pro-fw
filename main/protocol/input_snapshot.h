#ifndef MAIN_INPUT_SNAPSHOT_H
#define MAIN_INPUT_SNAPSHOT_H

#include "input/inputs.h"

void save_inputs(const Inputs *inputs);
const Inputs *latest_inputs(void);
const Inputs *reported_inputs(void);
uint8_t read_legacy_controls(uint8_t *out, uint8_t capacity);
uint8_t read_legacy_feedback(uint8_t *out, uint8_t capacity);
uint8_t read_legacy_keyboard(uint8_t *out, uint8_t capacity);

#endif
