#ifndef F5_AXES_H
#define F5_AXES_H
#include "platform.h"

void filter_axes(u16 *axis, int mode);
void set_axes(const u16 src[4], s16 dst[4], unsigned mode, unsigned sample);

#endif
