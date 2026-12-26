#ifndef MAIN_DISPLAY_DYNAMIC_LIGHTING_H
#define MAIN_DISPLAY_DYNAMIC_LIGHTING_H
#include "base/frame.h"
#ifdef F5_DYNAMIC_LIGHTING
void dynamic_lighting_update(const Inputs *inputs, uint32_t elapsed_ms);
#endif
#endif
