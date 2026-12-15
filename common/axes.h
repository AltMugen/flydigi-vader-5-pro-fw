#ifndef F5_AXES_H
#define F5_AXES_H
#include <stdlib.h>
#include "platform.h"

typedef struct {
    u16 mask, limit;
} AxisMode;

enum { AXIS_MODE_DEFAULT = 2, AXIS_MODE_MAX = 5 };

/* One mask and saturation limit per mode. Both filters use mode 2 as the fallback. */
static const AxisMode axis_table[AXIS_MODE_MAX + 1] = {
    {0xffc0, 0x7fc0}, {0xff00, 0x7f00}, {0xffc0, 0x7fc0},
    {0xfff0, 0x7fd0}, {0xff80, 0x7f80}, {0xffe0, 0x7fc0}
};

/* Modes 1 through 5 are selectable. The firmware tests only the low
 * byte of mode - 1 before using the original index. */
#define AXIS_MODE_VALID(mode) ((u8)((mode) - 1) < AXIS_MODE_MAX)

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
    if (!AXIS_MODE_VALID(mode))
        idx = AXIS_MODE_DEFAULT;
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
