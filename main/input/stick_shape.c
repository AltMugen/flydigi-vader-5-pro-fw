/* Makes a stick's output proportional to its travel, from the factory's
 * measurements in radius_tables.c. */
#include "input/stick_shape.h"
#include "base/axis_math.h"
#include "base/ram_code.h"
#include "input/radius_tables.h"

/* Angles are in 1/256 of a sector. A radius of CENTER or less is left alone. */
enum { QUADRANT = RADIUS_SECTORS / 4 * 256, CENTER = 256 };

static inline uint16_t abs_axis(int16_t value)
{
    uint16_t result = value;
    if (value < 0)
        result = -result;
    return result;
}

static inline uint32_t magnitude(int16_t x, int16_t y)
{
    uint16_t ax = abs_axis(x);
    uint16_t ay = abs_axis(y);
    uint32_t length = integer_sqrt((uint32_t)ax * ax + (uint32_t)ay * ay);
    return length > UINT16_MAX ? UINT16_MAX : length;
}

/* Approximate the angle in 1/256 of a sector, starting on the positive X axis. */
static inline uint16_t sector_angle(int16_t x, int16_t y)
{
    uint16_t ax = abs_axis(x);
    uint16_t ay = abs_axis(y);
    uint32_t sum = (uint32_t)ax + ay;
    if (!sum)
        return 0;

    uint32_t angle = (ay * QUADRANT + sum / 2) / sum;
    if (angle > QUADRANT)
        angle = QUADRANT;

    if (x < 0)
        angle = y >= 0 ? QUADRANT * 2 - angle : QUADRANT * 2 + angle;
    else if (y < 0)
        angle = QUADRANT * 4 - angle;
    return angle;
}

static inline uint32_t level_radius(unsigned level)
{
    return (level * INT16_MAX + RADIUS_LEVELS / 2) / RADIUS_LEVELS;
}

static inline uint16_t radial_sample(const uint16_t *row, uint16_t angle)
{
    uint8_t index = angle >> 8;
    uint8_t next = index + 1;
    if (next == RADIUS_SECTORS)
        next = 0;

    unsigned a = row[index];
    unsigned b = row[next];
    uint32_t weight = angle & 255;
    return (a * (256 - weight) + b * weight + 128) >> 8;
}

static inline bool at_center(uint16_t radius)
{
    return radius <= CENTER;
}

static inline bool outside_axis_range(uint16_t radius)
{
    return radius > INT16_MAX;
}

static inline uint16_t linearize_radius(const RadiusTable table, int16_t x, int16_t y)
{
    uint16_t radius = magnitude(x, y);
    if (outside_axis_range(radius))
        radius = INT16_MAX;

    uint16_t angle = sector_angle(x, y);
    if (angle == RADIUS_SECTORS * 256)
        angle = 0;

    uint16_t sample[RADIUS_LEVELS];
    for (unsigned i = 0; i < RADIUS_LEVELS; ++i)
        sample[i] = radial_sample(table[i], angle);

    if (radius <= CENTER)
        return radius;

    /* The first segment runs from the origin to the second level. */
    if (radius <= sample[1])
        return radius * level_radius(2) / sample[1];

    /* Invert the measured curve between neighboring radii. */
    for (uint8_t i = 2; i < RADIUS_LEVELS; ++i) {
        if (radius <= sample[i]) {
            uint32_t base = i * INT16_MAX;
            uint32_t low = (base + RADIUS_LEVELS / 2) / RADIUS_LEVELS;
            uint32_t high = (base + INT16_MAX + RADIUS_LEVELS / 2) / RADIUS_LEVELS;
            uint32_t width = sample[i] - sample[i - 1];
            if (width)
                low += (radius - sample[i - 1]) * (high - low) / width;
            return low > INT16_MAX ? INT16_MAX : low;
        }
    }
    return INT16_MAX;
}

/* Keep a single SRAM entry point for both sticks, including the null checks. */
__attribute__((noinline)) RAM_CODE void correct_radius(Side stick, int16_t *x, int16_t *y)
{
    if (!x || !y)
        return;

    const uint16_t (*table)[RADIUS_SECTORS] = radius_tables[stick == RIGHT ? RIGHT : LEFT];
    uint16_t original = magnitude(*x, *y);
    if (at_center(original))
        return;

    uint16_t target = linearize_radius(table, *x, *y);
    if (target == original)
        return;

    int32_t sx = *x * target / original;
    int32_t sy = *y * target / original;
    *x = clamp_axis(sx);
    *y = clamp_axis(sy);
}

RAM_CODE void correct_sticks(int16_t *axes)
{
    if (!axes)
        return;
    correct_radius(LEFT, &axes[AXIS_LX], &axes[AXIS_LY]);
    correct_radius(RIGHT, &axes[AXIS_RX], &axes[AXIS_RY]);
}

void stick_apply_radius(bool left, bool right, int16_t *axes)
{
    if (!axes)
        return;
    if (left)
        correct_radius(LEFT, &axes[AXIS_LX], &axes[AXIS_LY]);
    if (right)
        correct_radius(RIGHT, &axes[AXIS_RX], &axes[AXIS_RY]);
}
