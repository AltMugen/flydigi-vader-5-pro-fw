#include "mapping/geometry.h"
#include "mapping/zones.h"
#include <stdlib.h>

/* StickZones.mode and StickZone.sector. The wide mode lets neighbouring
 * directions overlap, so a diagonal presses both. */
enum { FOUR_WAY, EIGHT_WAY, FOUR_WAY_WIDE };
enum {
    SECTOR_UP,
    SECTOR_DOWN,
    SECTOR_LEFT,
    SECTOR_RIGHT,
    SECTOR_UP_LEFT,
    SECTOR_UP_RIGHT,
    SECTOR_DOWN_LEFT,
    SECTOR_DOWN_RIGHT
};

/* |y| / |x| scaled by 1000: the tangents of 22.5, 45 and 67.5 degrees, and the
 * value used when x is zero. */
enum {
    SLOPE_22 = 404,
    SLOPE_45 = 1000,
    SLOPE_67 = 2356,
    SLOPE_SCALE = 1000,
    SLOPE_VERTICAL = 10000
};

uint16_t zone_threshold(uint16_t value, uint16_t previous, uint16_t margin, uint16_t maximum)
{
    if (value > (uint32_t)previous + margin) {
        if (value >= margin)
            return value - margin;
        return 0;
    }
    if (previous > (uint32_t)value + margin) {
        if (value <= maximum - margin)
            return value + margin;
        return maximum;
    }
    return previous;
}

uint8_t axis_ratio(int32_t x, int32_t y)
{
    unsigned ax = abs(x);
    unsigned ay = abs(y);
    unsigned radius = ax > ay ? ax + (ay >> 1) : ay + (ax >> 1);
    if (radius > INT16_MAX)
        radius = INT16_MAX;
    return radius * 255 / INT16_MAX;
}

/* Where the sectors of a mode end. Up and down take the slopes from `vertical`
 * upwards, left and right those up to `horizontal`. Between the two lie the
 * diagonals of the eight-way mode; in the wide mode the two overlap. */
static const struct {
    uint16_t vertical, horizontal;
} sector_limits[] = {
    [FOUR_WAY] = {SLOPE_45, SLOPE_45},
    [EIGHT_WAY] = {SLOPE_67, SLOPE_22},
    [FOUR_WAY_WIDE] = {SLOPE_22, SLOPE_67},
};

bool in_sector(int16_t x, int16_t y, uint8_t mode, uint8_t sector)
{
    if (!x && !y)
        return false;
    if (sector >= 8 || mode >= 3)
        return false;
    /* This also leaves the diagonals to the eight-way mode. */
    const AngleRange *range = &direction_ranges[mode][sector];
    if (!range->start && !range->end && !range->wraps)
        return false;

    uint16_t ax = abs(x);
    uint16_t ay = abs(y);
    /* Border directions can match two sectors. */
    int slope = ax ? ay * SLOPE_SCALE / ax : SLOPE_VERTICAL;
    bool vertical = slope >= sector_limits[mode].vertical;
    bool horizontal = slope <= sector_limits[mode].horizontal;
    bool diagonal =
        slope <= sector_limits[mode].vertical && slope >= sector_limits[mode].horizontal;
    switch (sector) {
        case SECTOR_UP:
            return y > 0 && vertical;
        case SECTOR_DOWN:
            return y <= 0 && vertical;
        case SECTOR_LEFT:
            return x <= 0 && horizontal;
        case SECTOR_RIGHT:
            return x > 0 && horizontal;
        case SECTOR_UP_LEFT:
            return x <= 0 && y > 0 && diagonal;
        case SECTOR_UP_RIGHT:
            return x > 0 && y > 0 && diagonal;
        case SECTOR_DOWN_LEFT:
            return x <= 0 && y <= 0 && diagonal;
        case SECTOR_DOWN_RIGHT:
            return x > 0 && y <= 0 && diagonal;
        default:
            return false;
    }
}
