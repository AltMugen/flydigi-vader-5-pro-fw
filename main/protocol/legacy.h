#ifndef MAIN_LEGACY_H
#define MAIN_LEGACY_H

#include "input/inputs.h"

void legacy_frame(uint8_t *frame, uint8_t command, const void *payload, uint8_t size);
int handle_legacy(const uint8_t *request, unsigned size, uint8_t *reply, unsigned capacity);
void save_inputs(const Inputs *inputs);
void update_legacy_reports(const Inputs *inputs);
const Inputs *latest_inputs(void);
const Inputs *reported_inputs(void);
uint8_t read_legacy_controls(uint8_t *out, uint8_t capacity);
uint8_t read_legacy_feedback(uint8_t *out, uint8_t capacity);
uint8_t read_legacy_keyboard(uint8_t *out, uint8_t capacity);

#endif
