#include "mapping/geometry.h"
#include "mapping/zones.h"
#include <stdlib.h>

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

_Bool in_sector(int16_t x, int16_t y, uint8_t mode, uint8_t sector)
{
    if (!x && !y)
        return 0;
    if (sector >= 8 || mode >= 3)
        return 0;
    const AngleRange *range = &direction_ranges[mode][sector];
    if (!range->start && !range->end && !range->wraps)
        return 0;

    uint16_t ax = abs(x);
    uint16_t ay = abs(y);
    /* Slopes are scaled by 1000. Border directions can match two sectors. */
    int slope = ax ? ay * 1000 / ax : 10000;
    switch (mode) {
        default:
            switch (sector) {
                case 0:
                    return y > 0 && slope >= 1000;
                case 1:
                    return y <= 0 && slope >= 1000;
                case 2:
                    return x <= 0 && slope <= 1000;
                case 3:
                    return x > 0 && slope <= 1000;
                default:
                    break;
            }
            break;
        case 1:
            switch (sector) {
                case 0:
                    return y > 0 && slope >= 2356;
                case 1:
                    return y <= 0 && slope >= 2356;
                case 2:
                    return x <= 0 && slope <= 404;
                case 3:
                    return x > 0 && slope <= 404;
                case 4:
                    return x <= 0 && y > 0 && slope >= 404 && slope <= 2356;
                case 5:
                    return x > 0 && y > 0 && slope >= 404 && slope <= 2356;
                case 6:
                    return x <= 0 && y <= 0 && slope >= 404 && slope <= 2356;
                case 7:
                    return x > 0 && y <= 0 && slope >= 404 && slope <= 2356;
                default:
                    break;
            }
            break;
        case 2:
            switch (sector) {
                case 0:
                    return y > 0 && slope >= 404;
                case 1:
                    return y <= 0 && slope >= 404;
                case 2:
                    return x <= 0 && slope <= 2356;
                case 3:
                    return x > 0 && slope <= 2356;
                default:
                    break;
            }
            break;
    }
    return 0;
}
