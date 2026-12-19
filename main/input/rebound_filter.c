#include "stick.h"
#include "protocol/log.h"
#include "startup/ram_calls.h"

static const char right_label[] = "R";
static const char left_label[] = "L";
static const char log_rb_out[] = "RB%s OUT%c t%u r%u";
static const char log_rb_gate[] = "RB%s G%u r%u x%d y%d";

/* The branch weights preserve the order of the factory Thumb code. */
#define EXPECT(condition, p) __builtin_expect_with_probability(!!(condition), 1, p)

enum {
    CENTER_RADIUS = 6553,
    CENTER_SQ = CENTER_RADIUS * CENTER_RADIUS,
    SETTLED_RADIUS = 327,
    SETTLED_SQ = SETTLED_RADIUS * SETTLED_RADIUS,
    MIN_CROSSING_SPEED = 5000,
    DWELL_MS = 8,
    QUIET_MS = 40,
    MAX_HOLD_MS = 240,
    RELEASE_MS = 24,
    TRACE_MS = 10
};

static inline uint32_t distance_sq(int x, int y)
{
    return (uint32_t)x * x + (uint32_t)y * y;
}

/* The two Newton steps and final rounding are part of the filter.
 * Replacing this estimate with an exact square root changes the thresholds. */
static inline uint32_t estimate_nonzero(uint32_t square)
{
    unsigned shift = (31u - (unsigned)__builtin_clz(square)) / 2;
    uint32_t root = 1u << shift;
    root = (root + (square >> shift)) / 2;
    root = (root + square / root) / 2;
    uint32_t next = root + 1;
    return EXPECT(next * next <= square, 0.585) ? next : root;
}

static inline uint32_t estimate_root(uint32_t square)
{
    return EXPECT(square, 0.9) ? estimate_nonzero(square) : 0;
}

static inline unsigned percent(uint16_t radius)
{
    return ((unsigned)radius * 100 + INT16_MAX / 2) / INT16_MAX;
}

static inline unsigned trace_percent(uint16_t radius)
{
    unsigned result = percent(radius);
    return result > 100 ? 100 : (uint8_t)result;
}

static inline uint16_t add_ms(uint16_t value, uint16_t ms)
{
    unsigned elapsed = (unsigned)value + ms;
    if (EXPECT(elapsed > UINT16_MAX, 0.48))
        return UINT16_MAX;
    return elapsed;
}

/* A fast release can skip the center entirely between two successive samples.
 * Project the origin onto the segment, clamping to the nearest endpoint. */
static inline unsigned closest_square(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    int64_t dx = (int64_t)x1 - x0, dy = (int64_t)y1 - y0;
    int64_t length_sq = dx * dx + dy * dy;
    if (EXPECT(!length_sq, 0.34))
        return (int64_t)x0 * x0 + (int64_t)y0 * y0;
    int64_t projection = -(x0 * dx + y0 * dy);
    if (EXPECT(projection < 0, 0.55))
        projection = 0;
    else if (projection > length_sq)
        projection = length_sq;
    int64_t x = x0 + dx * projection / length_sq;
    int64_t y = y0 + dy * projection / length_sq;
    int64_t value = x * x + y * y;
    if (!value)
        return 0;
    if (value > UINT32_MAX)
        return UINT32_MAX;
    return value;
}

static inline int changed_sign(int32_t a, int32_t b)
{
    return (a > 0 && b < 0) || (a < 0 && b > 0);
}

/* C marks a sample inside the center. X marks a crossing between samples. */
static inline char detect_crossing(ReboundStick *stick, int x, int y, int32_t square,
                                   int *crossing, int32_t previous)
{
    *crossing = 0;
    if (EXPECT(square <= CENTER_SQ, 0.49) && EXPECT(previous > CENTER_SQ, 0.53)) {
        stick->crossing_speed = 0;
        stick->crossing_radius = estimate_root((uint32_t)square);
        *crossing = 1;
        return 'C';
    }
    stick->crossing_radius = 0;
    stick->crossing_speed = 0;
    if (previous > CENTER_SQ && EXPECT(square > CENTER_SQ, 0.335)) {
        /* A label boundary keeps GCC 12 from carrying a reload into the sign tests. */
        (void)&&test_signs;
    test_signs:
        ;
        int cross_x = changed_sign(stick->x, x);
        int cross_y = changed_sign(stick->y, y);
        if (cross_x || cross_y) {
            uint32_t nearest = closest_square(stick->x, stick->y, x, y);
            if (EXPECT(nearest <= CENTER_SQ, 0.52)) {
                stick->crossing_radius = nearest ? estimate_nonzero(nearest) : 0;
                *crossing = 1;
                return 'X';
            }
        }
    }
    return '-';
}

/* Suppress a fast return through the center until the stick settles or
 * a deliberate new movement breaks the gate. The first sample has no history. */
static inline uint8_t begin_gate(ReboundStick *stick, char event, uint16_t radius,
                                 int32_t square, const char *label)
{
    if (EXPECT(stick->active, 0.47)) {
        if (trace_flags & 1)
            trace_output("RB%s NO%c%c r%u s%ld", label, event, 'B', trace_percent(radius),
                         (int32_t)stick->held_ms);
        return 0;
    } else {
        int32_t speed = (int32_t)(stick->last_speed + stick->speed);
        stick->crossing_speed = speed;
        if (EXPECT(!stick->last_speed, 0.5)) {
            if (trace_flags & 1)
                trace_output("RB%s NO%c%c r%u s%ld", label, event, 'I', trace_percent(radius),
                             stick->speed);
            return 0;
        }
        if (EXPECT(speed > MIN_CROSSING_SPEED, 0.58)) {
            stick->active = 1;
            stick->held_ms = 0;
            stick->settled_ms = 0;
            stick->edge_ms = 0;
            stick->release_ms = 0;
            stick->next_log_ms = TRACE_MS;
            stick->outside = square > CENTER_SQ;
            stick->peak = stick->outside ? radius : 0;
            stick->last_peak = 0;
            stick->quiet_ms = 0;
            stick->last_radius = radius;
            stick->valley = radius;
            stick->crest = radius;
            stick->growth = 0;
            stick->direction = 0;
            if (trace_flags & 1)
                trace_output("RB%s IN%c r%u s%ld", label, event, trace_percent(radius), speed);
            return 1;
        }
        if (EXPECT(trace_flags & 1, 0.69))
            trace_output("RB%s NO%c%c r%u s%ld", label, event, 'S', trace_percent(radius), speed);
        return 0;
    }
}

static inline void end_gate(ReboundStick *stick)
{
    stick->active = 0;
    stick->held_ms = 0;
    stick->settled_ms = 0;
    stick->edge_ms = 0;
    stick->release_ms = RELEASE_MS;
    stick->next_log_ms = 0;
    stick->peak = stick->last_peak = stick->quiet_ms = 0;
    stick->last_radius = stick->valley = stick->crest = 0;
    stick->growth = stick->outside = 0;
    stick->direction = 0;
}

static inline uint8_t finish_peak(ReboundStick *stick, const char *label)
{
    uint16_t peak = stick->peak, previous = stick->last_peak;
    uint8_t growing = 0;
    if (EXPECT(peak >= CENTER_RADIUS, 0.64)) {
        if (EXPECT(previous >= CENTER_RADIUS, 0.47)) {
            if (peak > previous + previous * 60u / 100) {
                if (stick->growth != UINT8_MAX)
                    ++stick->growth;
            } else {
                stick->growth = 0;
            }
        }
        if (EXPECT(trace_flags & 1, 0.9))
            trace_output("RB%s PK p%u c%u n%u", label, trace_percent(previous),
                         trace_percent(peak), stick->growth);
        growing = stick->growth > 0;
        stick->last_peak = peak;
    } else {
        stick->growth = 0;
    }
    stick->peak = 0;
    stick->outside = 0;
    return growing;
}

/* A reversal larger than the noise floor restarts the quiet interval. */
static inline void track_reversal(ReboundStick *stick, uint16_t radius, const char *label)
{
    if (EXPECT(!stick->direction, 0.53)) {
        if (radius > stick->last_radius) {
            stick->direction = 1;
            stick->valley = stick->last_radius;
            stick->crest = radius;
            stick->last_radius = radius;
        } else if (EXPECT(radius < stick->last_radius, 0.61)) {
            stick->direction = -1;
            stick->crest = stick->last_radius;
            stick->valley = radius;
            stick->last_radius = radius;
        } else {
            stick->last_radius = radius;
        }
    } else if (EXPECT(stick->direction > 0, 0.59)) {
        if (EXPECT(radius > stick->crest, 0.49)) {
            stick->crest = radius;
            stick->last_radius = radius;
        } else if (EXPECT(stick->crest > (unsigned)radius + SETTLED_RADIUS, 0.52)) {
            uint16_t swing = stick->crest > stick->valley ? stick->crest - stick->valley : 0;
            stick->direction = -1;
            stick->valley = radius;
            stick->last_radius = radius;
            if (swing > SETTLED_RADIUS) {
                stick->quiet_ms = 0;
                if (trace_flags & 1)
                    trace_output("RB%s OS a%u", label, trace_percent(swing));
            }
        } else {
            stick->last_radius = radius;
        }
    } else if (EXPECT(radius < stick->valley, 0.51)) {
        stick->valley = radius;
        stick->last_radius = radius;
    } else if (radius > (unsigned)stick->valley + SETTLED_RADIUS) {
        stick->direction = 1;
        stick->crest = radius;
        stick->last_radius = radius;
    } else {
        stick->last_radius = radius;
    }
}

static inline void update_gate(ReboundStick *stick, int32_t square, uint16_t radius,
                               int x, int y, int crossing, uint8_t started, uint16_t ms,
                               const char *label)
{
    /* The edge threshold drops from 90% of travel to 80%, then 70%. */
    int32_t edge_sq;
    if (EXPECT(stick->held_ms < 40, 0.29))
        edge_sq = 29490 * 29490;
    else if (stick->held_ms >= 100)
        edge_sq = 22936 * 22936;
    else
        edge_sq = 26213 * 26213;

    stick->quiet_ms = add_ms(stick->quiet_ms, ms);
    char reason = '-';
    uint8_t done = 0;
    if (EXPECT(square <= SETTLED_SQ, 0.5003)) {
        stick->settled_ms += ms;
        if (EXPECT(stick->settled_ms >= DWELL_MS, 0.5)) {
            reason = 'S';
            done = 1;
        }
    } else {
        stick->settled_ms = 0;
    }

    uint8_t growing = 0;
    if (!started) {
        if (EXPECT(crossing, 0.51) && EXPECT(stick->outside, 0.48))
            growing = finish_peak(stick, label);
        if (square > CENTER_SQ) {
            stick->outside = 1;
            if (radius > stick->peak)
                stick->peak = radius;
        }
    }
    track_reversal(stick, radius, label);

    unsigned elapsed = (unsigned)stick->held_ms + ms;
    if (!done) {
        if (square >= edge_sq) {
            stick->edge_ms += ms;
            if (stick->edge_ms >= DWELL_MS) {
                done = 1;
                reason = 'U';
            }
        } else {
            stick->edge_ms = 0;
        }
        if (!done) {
            if (growing && elapsed >= 40) {
                done = 1;
                reason = 'O';
            } else if (stick->quiet_ms >= QUIET_MS) {
                done = 1;
                reason = 'Q';
            } else if (elapsed >= MAX_HOLD_MS) {
                done = 1;
                reason = 'T';
            }
        }
    }

    uint16_t next = stick->next_log_ms;
    if (EXPECT(elapsed > UINT16_MAX, 0.52))
        stick->held_ms = UINT16_MAX;
    else
        stick->held_ms = elapsed;

    if (done) {
        if (EXPECT(trace_flags & 1, 0.48)) {
            unsigned result = percent(radius);
            unsigned pct = result > 100 ? 100 : (uint8_t)result;
            trace_output(log_rb_out, label, reason, stick->held_ms, pct);
        }
        end_gate(stick);
    } else if (stick->held_ms >= next) {
        if (trace_flags & 1)
            trace_output(log_rb_gate, label, stick->held_ms, trace_percent(radius),
                         x * 100 / INT16_MAX, y * 100 / INT16_MAX);
        do {
            stick->next_log_ms += TRACE_MS;
        } while (stick->next_log_ms <= stick->held_ms);
    }
}

static inline void release_tick(ReboundStick *stick, uint16_t ms)
{
    uint16_t delay = stick->release_ms;
    stick->release_ms = ms >= delay ? 0 : delay - ms;
}

static inline uint16_t release_shift(uint16_t delay)
{
    uint16_t shift = (delay + 3u) / 4;
    if (shift > 6)
        shift = 6;
    return shift;
}

static inline void release_sample(ReboundStick *stick, int x, int y, int16_t *out_x,
                                  int16_t *out_y, uint16_t ms)
{
    uint16_t shift = release_shift(stick->release_ms);
    *out_x = x >> shift;
    *out_y = y >> shift;
    release_tick(stick, ms);
}

RAM_CODE void rebound_filter(ReboundStick *stick, int16_t *out_x, int16_t *out_y,
                              int32_t *gated, const char *label, uint16_t ms)
{
    int x = *out_x, y = *out_y;
    int32_t previous = stick->radius_sq;
    int32_t square;
    uint32_t root;
    /* Negative Y guarantees a nonzero radius. Preserve both paths and
     * saturate the (-32768, -32768) corner before estimating its root. */
    int negative = y < 0;
    if (EXPECT(negative, 0.49)) {
        uint32_t distance = distance_sq(x, y);
        square = distance > INT32_MAX ? INT32_MAX : (int32_t)distance;
        if (!square)
            __builtin_unreachable();
        root = estimate_nonzero(square);
    } else {
        uint32_t distance = distance_sq(x, y);
        square = distance > INT32_MAX ? INT32_MAX : (int32_t)distance;
        root = EXPECT(square, 0.06) ? estimate_nonzero(square) : 0;
    }
    uint16_t radius;
    if (root > UINT16_MAX)
        radius = UINT16_MAX;
    else
        radius = root;

    int crossing;
    char event = detect_crossing(stick, x, y, square, &crossing, previous);

    if (!ms)
        ms = 1;
    int vx = (x - stick->x) / ms;
    int vy = (y - stick->y) / ms;
    uint32_t velocity = distance_sq(vx, vy);
    stick->speed = EXPECT(velocity, 0.71) ? estimate_nonzero(velocity) : 0;

    uint8_t started = 0;
    if (EXPECT(crossing, 0.45))
        started = begin_gate(stick, event, radius, square, label);
    stick->last_speed = stick->speed;

    /* Export the gate state on entry, even when this sample closes it. */
    uint16_t active = stick->active;
    if (EXPECT(active, 0.477)) {
        update_gate(stick, square, radius, x, y, crossing, started, ms, label);
        if (stick->active) {
            *out_x = x >> 6;
            *out_y = y >> 6;
        } else {
            uint16_t shift = 0;
            if (stick->release_ms)
                shift = release_shift(stick->release_ms);
            *out_x = x >> shift;
            *out_y = y >> shift;
            release_tick(stick, ms);
        }
    } else if (EXPECT(stick->release_ms, 0.53)) {
        release_sample(stick, x, y, out_x, out_y, ms);
    } else {
        *out_x = x;
        *out_y = y;
        stick->free_x = x;
        stick->free_y = y;
        stick->held_ms = 0;
        stick->settled_ms = 0;
        stick->edge_ms = 0;
    }

    stick->radius_sq = square;
    stick->x = x;
    stick->y = y;
    *gated = active;
}

RAM_CODE void rebound_apply(Rebound *rebound, int16_t *axes, uint16_t ms)
{
    if (!rebound || !axes)
        return;
    int32_t left = 0, right = 0;

    rebound_filter(&rebound->stick[0], axes, axes + 1, &left, left_label, ms);
    rebound_filter(&rebound->stick[1], axes + 2, axes + 3, &right, right_label, ms);

    rebound->radius_sq[0] = rebound->stick[0].radius_sq;
    rebound->radius_sq[1] = rebound->stick[1].radius_sq;
    rebound->active[0] = left;
    rebound->active[1] = right;
    rebound->speed[0] = rebound->stick[0].speed;
    rebound->speed[1] = rebound->stick[1].speed;
    rebound->crossing_radius[0] = rebound->stick[0].crossing_radius;
    rebound->crossing_radius[1] = rebound->stick[1].crossing_radius;
    rebound->crossing_speed[0] = rebound->stick[0].crossing_speed;
    rebound->crossing_speed[1] = rebound->stick[1].crossing_speed;
}
