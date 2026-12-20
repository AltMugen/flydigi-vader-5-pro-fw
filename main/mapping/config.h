#ifndef MAIN_MAPPING_CONFIG_H
#define MAIN_MAPPING_CONFIG_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"
#include <stdbool.h>

extern MappingConfig mapping_config;
extern MappingLayer layer;

void clear_layer(void);
bool load_mapping(MappingConfig *live, const uint8_t *data, uint32_t size);
bool select_layer(uint8_t id);

#endif
