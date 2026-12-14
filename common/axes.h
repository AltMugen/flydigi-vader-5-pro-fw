#ifndef F5_AXES_H
#define F5_AXES_H
#include <stdlib.h>
#include "platform.h"

typedef struct {
    u16 mask, limit;
} AxisMode;

/* The six modes quantize signed input and saturate near full travel. */
extern const AxisMode axis_table[6] _attribute_aligned_(4);

/* The controller calls the RAM routine from two paths. The receiver
 * filters one packed report directly in its USB service loop. */
#ifdef F5_CONTROLLER
inline void filter_axes(u16 *axis, int mode)
#else
static inline void filter_axes(u16 *axis, int mode)
#endif
{
    if (!axis)
        return;
    int idx = mode;
    if ((u8)(mode - 1) > 4)
        idx = 2;
    u16 mask = axis_table[idx].mask;
    u16 limit = axis_table[idx].limit;
    for (int i = 0; i < 4; i++) {
        s16 raw = axis[i];
        u16 value = abs(raw) & mask;
        axis[i] = raw > 0 ? value : -value;
        if ((s16)axis[i] >= limit)
            axis[i] = 32767;
        else if ((s16)axis[i] <= -limit)
            axis[i] = -32768;
    }
}

#endif
