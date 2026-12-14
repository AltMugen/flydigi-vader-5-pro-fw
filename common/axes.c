#include "axes.h"

/* Mode 2 is the fallback. Each entry holds a magnitude mask and clip limit. */
const AxisMode axis_table[AXIS_MODE_MAX + 1] = {
    {0xffc0, 0x7fc0}, {0xff00, 0x7f00}, {0xffc0, 0x7fc0},
    {0xfff0, 0x7fd0}, {0xff80, 0x7f80}, {0xffe0, 0x7fc0}
};
