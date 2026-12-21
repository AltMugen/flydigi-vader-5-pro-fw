/* Correct the stick offsets induced by the two trigger magnets.
 *
 * A trigger carries a magnet, and pulling it shifts what the stick on the same
 * side reads by an amount that grows with the pull. The correction takes that
 * amount away again. It is a straight line for each axis:
 *
 *     shift = scale * travel / 255 + offset
 *
 * where travel is the trigger's pull from 0 to 255 and the result is in axis
 * units. So scale is what the magnet adds at a full pull, and offset is a
 * constant that applies as soon as the trigger has left its rest. The four
 * pairs of coefficients are the factory image's; how the factory arrived at
 * them is not known. */
#include "input/magnet_compensation.h"
#include "base/axis_math.h"
#include "base/ram_code.h"
#include "base/side.h"

enum {
    /* A trigger this close to its rest moves nothing. */
    TRAVEL_AT_REST = 2,
    TRAVEL_FULL = 255
};

static inline int shift_axis(uint8_t travel, int scale, int offset)
{
    if (travel <= TRAVEL_AT_REST)
        return 0;
    /* Divides to the nearest unit, whatever the sign. */
    int shift = scale * travel;
    if (shift <= 0)
        shift -= TRAVEL_FULL / 2;
    else
        shift += TRAVEL_FULL / 2;
    shift /= TRAVEL_FULL;
    shift += offset;
    return shift;
}

RAM_CODE inline void compensate_left(uint8_t travel, int16_t *x, int16_t *y)
{
    if (!x || !y)
        return;

    int dx = shift_axis(travel, 128, -2);
    int dy = shift_axis(travel, -294, 16);
    /* The horizontal correction is never negative, so only the lower end can
     * leave the range. */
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
    compensate_left(left, &axes[AXIS_LX], &axes[AXIS_LY]);
    compensate_right(right, &axes[AXIS_RX], &axes[AXIS_RY]);
}
