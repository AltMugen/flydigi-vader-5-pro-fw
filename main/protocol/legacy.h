#ifndef MAIN_LEGACY_H
#define MAIN_LEGACY_H

#include "input/inputs.h"

uint8_t post_frame(uint8_t priority, const uint8_t *frame, uint8_t allow_pending);
void legacy_frame(uint8_t *frame, uint8_t command, const void *payload, uint8_t size);
void update_legacy_reports(const Inputs *inputs);
const Inputs *latest_inputs(void);
const Inputs *reported_inputs(void);
uint8_t read_legacy_controls(uint8_t *out, uint8_t capacity);
uint8_t read_legacy_feedback(uint8_t *out, uint8_t capacity);
uint8_t read_legacy_keyboard(uint8_t *out, uint8_t capacity);

#endif
