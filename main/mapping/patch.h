#ifndef MAIN_MAPPING_PATCH_H
#define MAIN_MAPPING_PATCH_H

#include "mapping.h"
#include "xmul.h"

void mapping_build_info(MappingInfo *info);
int mapping_binding(const uint8_t *data, unsigned size, uint8_t source, Binding *binding,
                    uint8_t *target);
int mapping_set_button(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                       uint8_t target, uint8_t flags);
int mapping_set_turbo(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                      uint8_t target);
int mapping_set_grip(uint8_t *data, unsigned *size, unsigned limit, uint8_t level);
int mapping_set_stick(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t axis);

#endif
