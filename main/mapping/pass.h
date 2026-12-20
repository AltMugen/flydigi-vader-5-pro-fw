#ifndef MAIN_MAPPING_PASS_H
#define MAIN_MAPPING_PASS_H

#include "mapping/engine_io.h"

void sample_keys(const MappingInput *input);
void apply_curves(const MappingInput *input, FrameResult *out, uint32_t elapsed);
void process_actions(const MappingInput *input, FrameResult *out, uint16_t elapsed);

#endif
