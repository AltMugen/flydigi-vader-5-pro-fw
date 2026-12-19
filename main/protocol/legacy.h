#ifndef MAIN_LEGACY_H
#define MAIN_LEGACY_H

#include "input/inputs.h"
#include "transport.h"

uint8_t post_frame(uint8_t priority, const uint8_t *frame, uint8_t allow_pending);
void start_companion_pairing(void);
void set_companion_resolution(void);
int peek_frame(uint8_t *out);
int poll_frame(uint8_t *out);
int send_depth(uint8_t priority);
int send_capacity(uint8_t priority);
void link_stats(TransportStats *stats);
void legacy_frame(uint8_t *frame, uint8_t command, const void *payload, uint8_t size);
int handle_legacy(const uint8_t *request, unsigned size, uint8_t *reply, unsigned capacity);
void update_legacy_reports(const Inputs *inputs);
const Inputs *latest_inputs(void);
const Inputs *reported_inputs(void);
uint8_t read_legacy_controls(uint8_t *out, uint8_t capacity);
uint8_t read_legacy_feedback(uint8_t *out, uint8_t capacity);
uint8_t read_legacy_keyboard(uint8_t *out, uint8_t capacity);

#endif
