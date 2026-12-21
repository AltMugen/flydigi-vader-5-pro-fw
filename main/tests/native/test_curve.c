/* The response curves: their slopes, the widening of profile bytes and the
 * values between, on and past the nodes. */
#include "mapping/curve.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Puts a wide curve's fields together. `count` may exceed the two points
 * there is room for. */
static Curve wide(Point start, Point end, uint8_t count, Point first, Point second)
{
    Curve curve;
    memset(&curve, 0x5a, sizeof curve);
    curve.start = start;
    curve.end = end;
    curve.count = count;
    curve.points[0] = first;
    curve.points[1] = second;
    calc_slopes(&curve);
    return curve;
}

static Curve8 narrow(Point8 start, Point8 end, uint8_t count, Point8 first, Point8 second)
{
    Curve8 curve;
    memset(&curve, 0x5a, sizeof curve);
    curve.start = start;
    curve.end = end;
    curve.count = count;
    curve.points[0] = first;
    curve.points[1] = second;
    calc_slopes8(&curve);
    return curve;
}

#define NO_POINT {0x5a, 0x5a}

static void check_slopes(void)
{
    /* Output over input in Q16, cut toward zero. */
    Curve curve = wide((Point){0, 0}, (Point){400, 100}, 2, (Point){100, 200}, (Point){103, 190});
    assert(curve.slope[0] == 2 * 65536);
    assert(curve.slope[1] == -218453); /* -10/3 is -218453.33 */
    assert(curve.slope[2] == -19859);  /* -90/297 is -19859.39 */

    /* One segment for each gap between nodes; the unused ones are zero. */
    curve = wide((Point){10, 0}, (Point){30, 10}, 1, (Point){20, 30}, (Point)NO_POINT);
    assert(curve.slope[0] == 3 * 65536 && curve.slope[1] == -2 * 65536 && !curve.slope[2]);
    curve = wide((Point){0, 0}, (Point){32767, 32767}, 0, (Point)NO_POINT, (Point)NO_POINT);
    assert(curve.slope[0] == 65536 && !curve.slope[1] && !curve.slope[2]);

    /* A vertical step has no slope, and a count past two means two. */
    curve = wide((Point){0, 0}, (Point){200, 100}, 2, (Point){100, 10}, (Point){100, 50});
    assert(!curve.slope[1] && curve.slope[2] == 65536 / 2);
    for (unsigned count = 3; count <= UINT8_MAX; ++count) {
        Curve same =
            wide((Point){0, 0}, (Point){200, 100}, count, (Point){100, 10}, (Point){100, 50});
        assert(!memcmp(same.slope, curve.slope, sizeof same.slope));
        assert(same.count == count);
    }

    /* The same for a curve in profile bytes. */
    Curve8 small = narrow((Point8){0, 255}, (Point8){255, 255}, 2, (Point8){1, 0}, (Point8){4, 1});
    assert(small.slope[0] == -255 * 65536);
    assert(small.slope[1] == 21845); /* 1/3 is 21845.33 */
    assert(small.slope[2] == 66319); /* 254/251 is 66319.30 */
    small = narrow((Point8){7, 1}, (Point8){7, 9}, 0, (Point8)NO_POINT, (Point8)NO_POINT);
    assert(!small.slope[0] && !small.slope[1] && !small.slope[2]);
    puts("Curve slopes, unused segments and the point limit passed");
}

/* The slope from (x, y) to (x2, y2) in Q16, worked out without a sign. */
static int32_t exact_slope(unsigned x, unsigned y, unsigned x2, unsigned y2)
{
    if (x == x2)
        return 0;
    uint64_t dx = x2 > x ? x2 - x : x - x2;
    uint64_t dy = y2 > y ? y2 - y : y - y2;
    uint32_t slope = (uint32_t)((dy << 16) / dx);
    return (int32_t)((x2 > x) == (y2 > y) ? slope : -slope);
}

/* One curve in both widths, which goes from (low, 0) through the points it has
 * a count for to (high, full). Nothing but the slopes changes. */
static void check_slope_case(bool bytes, unsigned count, unsigned low, unsigned high,
                             const Point inner[2])
{
    unsigned full = bytes ? UINT8_MAX : UINT16_MAX;
    unsigned points = count < 2 ? count : 2;
    unsigned x[4] = {low}, y[4] = {0};
    for (unsigned i = 0; i < points; ++i) {
        x[i + 1] = inner[i].x;
        y[i + 1] = inner[i].y;
    }
    x[points + 1] = high;
    y[points + 1] = full;
    int32_t slope[3] = {0};
    for (unsigned i = 0; i <= points; ++i)
        slope[i] = exact_slope(x[i], y[i], x[i + 1], y[i + 1]);

    if (bytes) {
        Curve8 curve, expected;
        memset(&curve, 0x5a, sizeof curve);
        curve.start = (Point8){low, 0};
        curve.end = (Point8){high, full};
        curve.count = count;
        for (unsigned i = 0; i < points; ++i)
            curve.points[i] = (Point8){inner[i].x, inner[i].y};
        memcpy(&expected, &curve, sizeof expected);
        memcpy(expected.slope, slope, sizeof slope);
        calc_slopes8(&curve);
        assert(!memcmp(&curve, &expected, sizeof curve));
    } else {
        Curve curve, expected;
        memset(&curve, 0x5a, sizeof curve);
        curve.start = (Point){low, 0};
        curve.end = (Point){high, full};
        curve.count = count;
        for (unsigned i = 0; i < points; ++i)
            curve.points[i] = inner[i];
        memcpy(&expected, &curve, sizeof expected);
        memcpy(expected.slope, slope, sizeof slope);
        calc_slopes(&curve);
        assert(!memcmp(&curve, &expected, sizeof curve));
    }
}

static void check_slope_range(void)
{
    static const uint8_t counts[] = {0, 1, 2, 3, 255};
    for (unsigned width = 0; width < 2; ++width) {
        const unsigned full = width ? UINT8_MAX : UINT16_MAX, middle = full / 2;
        const unsigned ends[][2] = {{0, full}, {200, 50}, {9, 9}, {1, middle}};
        const unsigned firsts[] = {0, 1, 8, middle, full};
        for (unsigned n = 0; n < 5 * 4 * 5 * 3; ++n) {
            unsigned low = ends[n / 5 % 4][0], high = ends[n / 5 % 4][1];
            unsigned first = firsts[n / 20 % 5];
            const unsigned seconds[] = {low, first, full};
            const Point inner[2] = {{first, full}, {seconds[n / 100], 0}};
            check_slope_case(width, counts[n % 5], low, high, inner);
        }
    }
    puts("Signed slopes over the whole range of both widths passed");
}

static void check_expansion(void)
{
    /* A stick widens a byte by 7 bits and a trigger by 2. The byte 255 is
     * the top of the range, and 254 is still just shifted. */
    static const Curve8 raw = {
        .start = {1, 2}, .end = {255, 255}, .count = 2, .points = {{8, 16}, {254, 100}}};
    Curve curve;
    expand_stick_curve(&raw, &curve);
    assert(curve.count == 2);
    assert(curve.start.x == 128 && curve.start.y == 256);
    assert(curve.points[0].x == 1024 && curve.points[0].y == 2048);
    assert(curve.points[1].x == 32512 && curve.points[1].y == 12800);
    assert(curve.end.x == 32767 && curve.end.y == 32767);
    assert(curve.slope[0] == 2 * 65536); /* filled in as well: 1792/896 */

    expand_trigger_curve(&raw, &curve);
    assert(curve.count == 2);
    assert(curve.start.x == 4 && curve.start.y == 8);
    assert(curve.points[0].x == 32 && curve.points[0].y == 64);
    assert(curve.points[1].x == 1016 && curve.points[1].y == 400);
    assert(curve.end.x == 1023 && curve.end.y == 1023);
    assert(curve.slope[0] == 2 * 65536);

    /* The top of the trigger range holds for every byte of 255. */
    static const Curve8 full = {
        .start = {255, 255}, .end = {255, 255}, .count = 2, .points = {{255, 255}, {255, 255}}};
    expand_trigger_curve(&full, &curve);
    assert(curve.start.x == 1023 && curve.start.y == 1023);
    for (unsigned i = 0; i < CURVE_POINTS_MAX; ++i)
        assert(curve.points[i].x == 1023 && curve.points[i].y == 1023);

    /* On a stick it holds for the x of every node and the y of the end; the
     * y of the start and of the points is 255 shifted. */
    expand_stick_curve(&full, &curve);
    assert(curve.start.x == 32767 && curve.start.y == 32640);
    for (unsigned i = 0; i < CURVE_POINTS_MAX; ++i)
        assert(curve.points[i].x == 32767 && curve.points[i].y == 32640);
    assert(curve.end.x == 32767 && curve.end.y == 32767);

    /* The gyro's rate takes 4 bits and its output 7, with no rounding up. */
    expand_gyro_curve(&raw, &curve);
    assert(curve.count == 2);
    assert(curve.start.x == 16 && curve.start.y == 256);
    assert(curve.points[0].x == 128 && curve.points[0].y == 2048);
    assert(curve.points[1].x == 4064 && curve.points[1].y == 12800);
    assert(curve.end.x == 4080 && curve.end.y == 32640);
    assert(curve.slope[0] == 16 * 65536); /* 1792/112 */

    /* A count past two widens the two points there are and keeps the count,
     * which the slopes and the values read as two. */
    static void (*const expand[])(const Curve8 *, Curve *) = {
        expand_stick_curve, expand_trigger_curve, expand_gyro_curve};
    for (unsigned kind = 0; kind < 3; ++kind) {
        Curve two;
        memset(&two, 0x5a, sizeof two);
        expand[kind](&raw, &two);
        for (unsigned count = 3; count <= UINT8_MAX; ++count) {
            Curve8 many = raw;
            many.count = count;
            memset(&curve, 0x5a, sizeof curve);
            expand[kind](&many, &curve);
            assert(curve.count == count);
            curve.count = 2;
            assert(!memcmp(&curve, &two, sizeof curve));
        }
    }

    /* Only the targets 1 to 3 have a gyro curve. */
    for (unsigned target = 0; target < 260; ++target) {
        Curve set, before;
        memset(&set, 0x5a, sizeof set);
        before = set;
        set_gyro_curve(&raw, &set, target);
        if (target >= 1 && target <= 3)
            assert(set.end.x == 4080 && set.points[1].y == 12800 && set.slope[0] == 16 * 65536);
        else
            assert(!memcmp(&set, &before, sizeof set));
    }

    /* With fewer points the ones that are not there stay as they were. */
    for (unsigned count = 0; count < 2; ++count) {
        Curve8 fewer = {.start = {4, 6}, .end = {240, 238}, .count = count, .points = {{15, 39}}};
        memset(&curve, 0x5a, sizeof curve);
        set_gyro_curve(&fewer, &curve, 1);
        assert(curve.start.x == 64 && curve.start.y == 768 && curve.count == count);
        assert(curve.end.x == 3840 && curve.end.y == 30464);
        assert(curve.points[0].x == (count ? 240 : 0x5a5a));
        assert(curve.points[0].y == (count ? 4992 : 0x5a5a));
        assert(curve.points[1].x == 0x5a5a && curve.points[1].y == 0x5a5a);
    }
    puts("Widening of stick, trigger and gyro curves passed");
}

static void check_linear(void)
{
    /* The straight line from corner to corner is linear on every axis, and
     * a change to any field that matters makes it something else. */
    static const Curve8 line = {.end = {255, 255}};
    assert(curve8_is_linear(&line));
    Curve curve;
    expand_stick_curve(&line, &curve);
    assert(curve_is_linear(&curve, STICK_LEVEL_FULL, STICK_LEVEL_FULL));
    assert(!curve_is_linear(&curve, STICK_LEVEL_FULL - 1, STICK_LEVEL_FULL));
    assert(!curve_is_linear(&curve, STICK_LEVEL_FULL, STICK_LEVEL_FULL - 1));
    for (unsigned value = 0; value <= STICK_LEVEL_FULL; ++value)
        assert(eval_curve(value, &curve, true) == value);

    expand_trigger_curve(&line, &curve);
    assert(curve_is_linear(&curve, TRIGGER_LEVEL_FULL, TRIGGER_LEVEL_FULL));
    for (unsigned value = 0; value <= TRIGGER_LEVEL_FULL; ++value)
        assert(eval_curve(value, &curve, true) == value);

    expand_gyro_curve(&line, &curve);
    assert(curve_is_linear(&curve, GYRO_RATE_FULL, GYRO_LEVEL_FULL));
    for (unsigned value = 0; value <= GYRO_RATE_FULL; ++value)
        assert(eval_curve(value, &curve, true) == value * 8);

    static const Curve8 bent[] = {
        {.start = {1, 0}, .end = {255, 255}},
        {.start = {0, 1}, .end = {255, 255}},
        {.end = {254, 255}},
        {.end = {255, 254}},
        {.end = {255, 255}, .count = 1},
    };
    for (unsigned i = 0; i < sizeof bent / sizeof bent[0]; ++i) {
        assert(!curve8_is_linear(&bent[i]));
        expand_trigger_curve(&bent[i], &curve);
        assert(!curve_is_linear(&curve, TRIGGER_LEVEL_FULL, TRIGGER_LEVEL_FULL));
    }

    Curve8 motor = line;
    calc_slopes8(&motor);
    for (unsigned value = 0; value <= UINT8_MAX; ++value)
        assert(eval_feedback(value, &motor) == value);
    puts("Linear curves return their input passed");
}

/* How far `result` lies above the exact line from (x0, y0) to (x1, y1) at
 * `value`, times the width of the segment. */
static int64_t excess(Point a, Point b, unsigned value, unsigned result)
{
    int64_t dx = b.x - a.x, dy = b.y - a.y;
    return ((int64_t)result - a.y) * dx - ((int64_t)value - a.x) * dy;
}

/* Walks a curve with nodes in order and distinct x, input by input. */
static void check_wide_polyline(const Point *nodes, unsigned count)
{
    Curve curve =
        wide(nodes[0], nodes[count - 1], count - 2, count > 2 ? nodes[1] : (Point)NO_POINT,
             count > 3 ? nodes[2] : (Point)NO_POINT);

    for (unsigned value = 0; value < nodes[0].x; ++value) {
        assert(eval_curve(value, &curve, true) == nodes[0].y);
        assert(eval_curve(value, &curve, false) == nodes[0].y);
    }
    for (unsigned i = 0; i + 1 < count; ++i) {
        Point a = nodes[i], b = nodes[i + 1];
        int64_t dx = b.x - a.x;
        unsigned previous = a.y;
        for (unsigned value = a.x; value < b.x; ++value) {
            unsigned result = eval_curve(value, &curve, true);
            assert(result == eval_curve(value, &curve, false));
            /* A node is exact. Between nodes the cut of the Q16 slope costs
             * less than half a unit over half the 16-bit range, and the
             * final floor less than one. */
            if (value == a.x)
                assert(result == a.y);
            int64_t error = 2 * excess(a, b, value, result);
            assert(error > -3 * dx && error < dx);
            assert(b.y >= a.y ? result >= previous : result <= previous);
            assert(b.y >= a.y ? result <= b.y : result + 1u >= b.y);
            previous = result;
        }
    }

    /* A clamped curve ends at its end. The other one goes on along the last
     * segment until the 16-bit range stops it. */
    Point a = nodes[count - 2], b = nodes[count - 1];
    int64_t dx = b.x - a.x;
    for (unsigned value = b.x; value <= UINT16_MAX; ++value) {
        assert(eval_curve(value, &curve, true) == b.y);
        unsigned result = eval_curve(value, &curve, false);
        if (value == b.x)
            assert(result == b.y);
        int64_t error = excess(a, b, value, result);
        if (result == 0)
            assert(error > -2 * dx);
        else if (result == UINT16_MAX)
            assert(error < dx);
        else
            assert(error > -2 * dx && error < dx);
    }
}

static void check_wide_values(void)
{
    static const Point line[] = {{0, 0}, {32767, 32767}};
    static const Point dead_zone[] = {{3000, 500}, {30000, 32767}};
    static const Point falling[] = {{100, 30000}, {20000, 100}};
    static const Point steep[] = {{1000, 0}, {1010, 30000}};
    static const Point bent[] = {{0, 0}, {8000, 20000}, {32767, 32767}};
    static const Point valley[] = {{50, 9000}, {700, 3}, {20001, 7}, {32767, 30000}};
    static const Point plateau[] = {{0, 100}, {1000, 5000}, {9000, 5000}, {10000, 4000}};
    static const Point close[] = {{0, 0}, {1, 7}, {2, 1}, {3, 9}};
    check_wide_polyline(line, 2);
    check_wide_polyline(dead_zone, 2);
    check_wide_polyline(falling, 2);
    check_wide_polyline(steep, 2);
    check_wide_polyline(bent, 3);
    check_wide_polyline(valley, 4);
    check_wide_polyline(plateau, 4);
    check_wide_polyline(close, 4);
    puts("Curve values at, between and past the nodes passed");
}

static void check_steps(void)
{
    /* Two points at one input are a step: the later one holds there. */
    Curve curve = wide((Point){0, 0}, (Point){200, 100}, 2, (Point){100, 10}, (Point){100, 50});
    unsigned before = eval_curve(99, &curve, true);
    assert(before == 9);
    assert(eval_curve(100, &curve, true) == 50);
    assert(eval_curve(102, &curve, true) == 51);

    /* A step at the start, and the count that says more than two. */
    curve = wide((Point){50, 5}, (Point){150, 120}, 200, (Point){50, 20}, (Point){100, 70});
    assert(eval_curve(49, &curve, true) == 5);
    assert(eval_curve(50, &curve, true) == 20);
    assert(eval_curve(75, &curve, true) == 45);
    assert(eval_curve(125, &curve, true) == 95);

    /* A step at the end has no slope to go on with, so the segment before it
     * is extended. */
    curve = wide((Point){0, 0}, (Point){200, 300}, 2, (Point){100, 100}, (Point){200, 200});
    assert(eval_curve(199, &curve, false) == 199);
    assert(eval_curve(200, &curve, false) == 300);
    assert(eval_curve(250, &curve, false) == 250);
    assert(eval_curve(250, &curve, true) == 300);
    curve = wide((Point){0, 0}, (Point){100, 300}, 2, (Point){100, 100}, (Point){100, 200});
    assert(eval_curve(150, &curve, false) == 150);

    /* Two steps at the end, one on top of the other. */
    curve = wide((Point){0, 0}, (Point){100, 300}, 2, (Point){100, 100}, (Point){100, 200});
    assert(eval_curve(99, &curve, false) == 99 && eval_curve(99, &curve, true) == 99);
    assert(eval_curve(100, &curve, false) == 300 && eval_curve(100, &curve, true) == 300);
    assert(eval_curve(101, &curve, false) == 101 && eval_curve(101, &curve, true) == 300);

    /* Past its end a curve goes on until the 16-bit range stops it. */
    curve = wide((Point){10, 20}, (Point){100, 200}, 0, (Point)NO_POINT, (Point)NO_POINT);
    assert(eval_curve(0, &curve, false) == 20 && eval_curve(11, &curve, false) == 22);
    assert(eval_curve(UINT16_MAX, &curve, false) == UINT16_MAX);
    curve = wide((Point){0, 100}, (Point){200, 100}, 1, (Point){100, 200}, (Point)NO_POINT);
    assert(eval_curve(99, &curve, false) == 199 && eval_curve(101, &curve, false) == 199);
    assert(eval_curve(400, &curve, false) == 0 && eval_curve(400, &curve, true) == 100);
    puts("Steps between points at one input passed");
}

static void check_feedback_polyline(const Point8 *nodes, unsigned count)
{
    Curve8 curve =
        narrow(nodes[0], nodes[count - 1], count - 2, count > 2 ? nodes[1] : (Point8)NO_POINT,
               count > 3 ? nodes[2] : (Point8)NO_POINT);
    unsigned segment = 0;
    for (unsigned value = 0; value <= UINT8_MAX; ++value) {
        unsigned result = eval_feedback(value, &curve);
        if (value < nodes[0].x) {
            assert(result == nodes[0].y);
            continue;
        }
        while (segment < count - 1 && value >= nodes[segment + 1].x)
            ++segment;
        if (segment == count - 1) {
            assert(result == nodes[count - 1].y);
            continue;
        }
        Point a = {nodes[segment].x, nodes[segment].y};
        Point b = {nodes[segment + 1].x, nodes[segment + 1].y};
        if (value == a.x)
            assert(result == a.y);
        /* A byte's range is too short for the slope's cut to show beyond the
         * floor: the result is the exact value or less than one below it, or
         * just one below where the exact value is whole. */
        int64_t error = excess(a, b, value, result);
        assert(error <= 0 && error >= a.x - b.x);
    }
}

static void check_feedback(void)
{
    static const Point8 line[] = {{0, 0}, {255, 255}};
    static const Point8 window[] = {{20, 30}, {200, 220}};
    static const Point8 falling[] = {{1, 255}, {254, 0}};
    static const Point8 bent[] = {{0, 10}, {128, 240}, {255, 255}};
    static const Point8 valley[] = {{0, 200}, {60, 3}, {61, 250}, {254, 77}};
    check_feedback_polyline(line, 2);
    check_feedback_polyline(window, 2);
    check_feedback_polyline(falling, 2);
    check_feedback_polyline(bent, 3);
    check_feedback_polyline(valley, 4);

    /* A step, and a count past two. */
    Curve8 curve =
        narrow((Point8){0, 0}, (Point8){200, 100}, 255, (Point8){100, 10}, (Point8){100, 50});
    assert(eval_feedback(99, &curve) == 9);
    assert(eval_feedback(100, &curve) == 50);
    assert(eval_feedback(102, &curve) == 51);
    assert(eval_feedback(200, &curve) == 100 && eval_feedback(255, &curve) == 100);

    /* Slopes steeper than the points give run into both ends of the range. */
    curve = narrow((Point8){10, 10}, (Point8){200, 30}, 1, (Point8){100, 200}, (Point8)NO_POINT);
    curve.slope[0] = 4 * 65536;
    curve.slope[1] = -4 * 65536;
    for (unsigned value = 10; value < 200; ++value) {
        int exact = value < 100 ? 10 + 4 * ((int)value - 10) : 200 - 4 * ((int)value - 100);
        assert(eval_feedback(value, &curve) == (exact < 0 ? 0 : exact > 255 ? 255 : exact));
    }
    puts("Motor curve values passed");
}

int main(void)
{
    check_slopes();
    check_slope_range();
    check_expansion();
    check_linear();
    check_wide_values();
    check_steps();
    check_feedback();
    return 0;
}
