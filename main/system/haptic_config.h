#ifndef MAIN_HAPTIC_CONFIG_H
#define MAIN_HAPTIC_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

enum { HCFG_SIZE = 8 };

void hcfg_load(uint8_t slot);
bool hcfg_reset(uint8_t slot);
bool hcfg_available(void);
uint32_t hcfg_generation(void);
uint16_t hcfg_export(uint8_t *out, uint16_t capacity);
/* Validated full commit: persistent write/readback before updating live policy. */
bool hcfg_commit(uint8_t slot, const uint8_t *data, uint16_t size);

#endif
