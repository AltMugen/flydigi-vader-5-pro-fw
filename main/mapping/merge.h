#ifndef MAIN_MAPPING_MERGE_H
#define MAIN_MAPPING_MERGE_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"

void merge_actions(MappingRuntime *rt, const MappingLayer *layer, FrameResult *out);

#endif
