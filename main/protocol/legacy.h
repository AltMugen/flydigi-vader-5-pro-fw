#ifndef MAIN_LEGACY_H
#define MAIN_LEGACY_H

#include "input/inputs.h"

/* The diagnostic commands, in the range command.h sets apart for them. A
 * reply carries the command of its request unless it is listed here. */
typedef enum {
    LEGACY_SYSTEM = 0x30,           /* echo, version and trace settings */
    LEGACY_TRACE = 0x31,            /* sent unasked: one line of the trace */
    LEGACY_DIAGNOSTIC = 0x34,       /* snapshots, injections and settings by group */
    LEGACY_DIAGNOSTIC_REPLY = 0x35, /* the reply to LEGACY_DIAGNOSTIC */
    LEGACY_EVENT = 0x36,            /* sent unasked: one queued event */
    LEGACY_UNSUPPORTED = 0x37,      /* always answered with DIAGNOSTIC_UNKNOWN */
    LEGACY_TEST_STREAM = 0x3c       /* the test stream, both its control and its data */
} LegacyCommand;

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
