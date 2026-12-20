#ifndef MAIN_LIGHTING_PRESETS_H
#define MAIN_LIGHTING_PRESETS_H

#include "lighting/record.h"
#include <stdint.h>

/* The one copy of the common default. */
extern const DefaultLighting common_lighting;

/* The record a model starts with: its own preset, or the common default. */
const void *default_lighting(uint8_t model, uint16_t *size);

#endif
