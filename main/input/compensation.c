/* Correct the stick offsets induced by the two trigger magnets. */
#include "stick.h"
#include "base/axis_math.h"
#include "base/ram_code.h"

static inline int shift_axis(uint8_t travel, int scale, int offset)
{
    if (travel <= 2)
        return 0;
    int shift = scale * travel;
    if (shift <= 0)
        shift -= 127;
    else
        shift += 127;
    shift /= 255;
    shift += offset;
    return shift;
}

RAM_CODE inline void compensate_left(uint8_t travel, int16_t *x, int16_t *y)
{
    if (!x || !y)
        return;

    int dx = shift_axis(travel, 128, -2);
    int dy = shift_axis(travel, -294, 16);
    /* The horizontal correction is never negative. */
    int sx = *x - dx;
    *x = (int16_t)(sx < INT16_MIN ? INT16_MIN : sx);
    *y = clamp_axis(*y - dy);
}

RAM_CODE inline void compensate_right(uint8_t travel, int16_t *x, int16_t *y)
{
    if (!x || !y)
        return;

    int dx = shift_axis(travel, -28, 1);
    int dy = shift_axis(travel, -27, -1);
    *x = clamp_axis(*x - dx);
    *y = clamp_axis(*y - dy);
}

RAM_CODE void compensate_sticks(uint8_t left, uint8_t right, int16_t *axes)
{
    if (!axes)
        return;
    compensate_left(left, axes, axes + 1);
    compensate_right(right, axes + 2, axes + 3);
}
