#ifndef MAIN_MAPPING_PASS_H
#define MAIN_MAPPING_PASS_H

#include "mapping/io.h"

void sample_keys(const MappingInput *input);
void apply_curves(const MappingInput *input, MappingResult *out, uint32_t elapsed);
void process_actions(const MappingInput *input, MappingResult *out, uint16_t elapsed);

#endif
