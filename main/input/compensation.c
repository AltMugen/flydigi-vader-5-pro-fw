/* Correct the stick offsets induced by the two trigger magnets. */
#include "stick.h"
#include "axis_math.h"

static inline int shift_axis(uint8_t travel, int scale, int offset)
{
    if (travel <= 2)
        return 0;
    int shift = scale * travel;
    if (shift <= 0)
        shift -= 127;
    else
        shift += 127;
    return shift / 255 + offset;
}

void compensate_right(uint8_t travel, int16_t *x, int16_t *y)
{
    if (!x || !y)
        return;

    int dx = shift_axis(travel, -28, 1);
    int dy = shift_axis(travel, -27, -1);
    *x = clamp_axis(*x - dx);
    *y = clamp_axis(*y - dy);
}
