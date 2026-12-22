#ifndef MAIN_MAPPING_CONFIG_H
#define MAIN_MAPPING_CONFIG_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"
#include <stdbool.h>

void clear_layer(MappingLayer *layer);

/* Checks the blob with check_blob(), replaces the configuration, expands
 * the base layer and clears what the old mapping held. A blob that fails its
 * checks changes neither the configuration nor the layer. The configuration
 * keeps a copy of the layers for select_layer(), so the caller may change the
 * blob afterwards: the profile cache takes the next record in the same place,
 * and the engine may refuse that one and go on with this. */
bool load_mapping(MappingRuntime *rt, MappingConfig *live, MappingLayer *layer, const uint8_t *data,
                  uint32_t size);

/* Whether load_mapping() would take the blob. Changes nothing. */
bool can_load_mapping(const uint8_t *data, uint32_t size);

/* Expands a layer of the loaded blob in place of the one in use. */
bool select_layer(const MappingConfig *config, MappingLayer *layer, uint8_t id);

#endif
