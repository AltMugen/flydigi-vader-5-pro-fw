#ifndef MAIN_STICK_CONFIG_H
#define MAIN_STICK_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

enum { DBCF_SIZE = 8 };

void dbcf_load(void);
bool dbcf_reset(void);
bool dbcf_available(void);
uint32_t dbcf_generation(void);
uint16_t dbcf_export(uint8_t *out, uint16_t capacity);
/* Queue, not durable acknowledgement. Service in settings task only. */
bool dbcf_commit(const uint8_t *data, uint16_t size);
bool dbcf_set_enabled(bool enabled);
void dbcf_service(void);

#endif
