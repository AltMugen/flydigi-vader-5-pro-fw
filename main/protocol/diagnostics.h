#ifndef MAIN_DIAGNOSTICS_H
#define MAIN_DIAGNOSTICS_H

#include <stdint.h>

typedef uint8_t Injection(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                          uint8_t capacity, uint8_t *written);
typedef uint8_t Snapshot(uint8_t *out, uint8_t capacity);
typedef uint8_t Diagnostic(uint8_t op, const uint8_t *request, uint8_t size,
                           uint8_t *out, uint8_t capacity, uint8_t *written);

Diagnostic read_settings, read_group8, read_group9;

uint8_t inject(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size,
               uint8_t *out, uint8_t capacity, uint8_t *written);
uint8_t snapshot(uint8_t group, const uint8_t *data, uint8_t size,
                 uint8_t *out, uint8_t capacity, uint8_t *written);

uint8_t subscribe(uint8_t group, uint8_t period, uint8_t enabled);
uint8_t poll_snapshots(uint8_t *frame, uint8_t capacity);

#endif
