#ifndef MAIN_DIAGNOSTIC_COMMANDS_H
#define MAIN_DIAGNOSTIC_COMMANDS_H

#include <stdint.h>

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

/* What reads one group of LEGACY_DIAGNOSTIC: it is given the whole request,
 * fills out and says in written how much, and returns zero or a
 * DiagnosticStatus. */
typedef uint8_t Diagnostic(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                           uint8_t capacity, uint8_t *written);

/* The settings group. Defined in system/record_reads.c, next to the records
 * it reads. */
Diagnostic read_settings;

void legacy_frame(uint8_t *frame, uint8_t command, const void *payload, uint8_t size);
int handle_legacy(const uint8_t *request, unsigned size, uint8_t *reply, unsigned capacity);

#endif
