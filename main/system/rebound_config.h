#ifndef MAIN_REBOUND_CONFIG_H
#define MAIN_REBOUND_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

enum { RBCF_SIZE = 8 };

void rbcf_load(void);
bool rbcf_reset(void);
bool rbcf_available(void);
uint32_t rbcf_generation(void);
uint16_t rbcf_export(uint8_t *out, uint16_t capacity);
/* Queue, not durable acknowledgement. Service in settings task only. */
bool rbcf_commit(const uint8_t *data, uint16_t size);
bool rbcf_set_enabled(bool enabled);
void rbcf_service(void);

#endif
