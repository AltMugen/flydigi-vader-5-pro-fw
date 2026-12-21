#ifndef MAIN_INJECTION_H
#define MAIN_INJECTION_H

#include "protocol/command.h"
#include <stdint.h>

/* Carries out operation op of an injection group with the arguments in data,
 * and puts what it answers in out, saying in written how much; written is
 * always given. DIAGNOSTIC_OK means the operation was carried out. */
DiagnosticStatus inject(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                        uint8_t capacity, uint8_t *written);

#endif
