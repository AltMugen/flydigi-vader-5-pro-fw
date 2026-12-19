/* Stick axis filters: mask the low bits and saturate near full deflection. */
#include <stdlib.h>
#include "axes.h"

typedef struct {
    u16 mask, limit;
} AxisMode;

enum { AXIS_MODE_DEFAULT = 2, AXIS_MODE_MAX = 5 };

/* One mask and saturation limit per resolution code. The main MCU sends
 * codes 1 to 5 for 8, 10, 12, 9 and 11 bits; code 2 is the fallback. */
static const AxisMode axis_table[AXIS_MODE_MAX + 1] = {{0xffc0, 0x7fc0}, {0xff00, 0x7f00},
                                                       {0xffc0, 0x7fc0}, {0xfff0, 0x7fd0},
                                                       {0xff80, 0x7f80}, {0xffe0, 0x7fc0}};

static const AxisMode *axis_mode_for(unsigned mode)
{
    if (mode < 1 || mode > AXIS_MODE_MAX)
        mode = AXIS_MODE_DEFAULT;
    return &axis_table[mode];
}

static s16 filter_axis(s16 raw, const AxisMode *mode, int offset)
{
    s16 value = (s16)(abs(raw) & mode->mask);
    if (raw <= 0)
        value = (s16)-value;
    if (value >= mode->limit)
        return 32767;
    if (value <= -(int)mode->limit)
        return -32768;
    return (s16)(value + offset);
}

_attribute_ram_code_sec_ void filter_axes(u16 *axis, int mode)
{
    if (!axis)
        return;
    const AxisMode *filter = axis_mode_for(mode);
    for (int i = 0; i < 4; ++i)
        axis[i] = (u16)filter_axis((s16)axis[i], filter, 0);
}

/* Alternate a one-unit offset on repeated stick samples. */
void set_axes(const u16 src[4], s16 dst[4], unsigned mode, unsigned sample)
{
    const AxisMode *filter = axis_mode_for(mode);
    int offset = (sample & 1) ? -1 : 1;
    for (int i = 0; i < 4; ++i)
        dst[i] = filter_axis((s16)src[i], filter, offset);
}
