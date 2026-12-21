#ifndef MAIN_SNAPSHOT_H
#define MAIN_SNAPSHOT_H

#include <stdbool.h>
#include <stdint.h>

/* snapshot() and subscribe() return a DiagnosticStatus (protocol/command.h). */
uint8_t snapshot(uint8_t group, const uint8_t *data, uint8_t size, uint8_t *out, uint8_t capacity,
                 uint8_t *written);
uint8_t subscribe(uint8_t group, uint8_t period, bool enabled);
uint8_t poll_snapshots(uint8_t *frame, uint8_t capacity);

#endif
