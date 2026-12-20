/* Holds back the swing of a stick that was let go and snapped back through
 * the center. */
#include "input/rebound.h"
#include "base/trace.h"
#include "base/ram_code.h"
#include <stdbool.h>
#include <string.h>

static const char right_label[] = "R";
static const char left_label[] = "L";
static const char log_rb_out[] = "RB%s OUT%c t%u r%u";
static const char log_rb_gate[] = "RB%s G%u r%u x%d y%d";

/* Radii are in axis units, where INT16_MAX is the end of travel. */
enum {
    /* 20 % of travel. A stick that comes back inside it has reached the center. */
    CENTER_RADIUS = 6553,
    CENTER_SQ = CENTER_RADIUS * CENTER_RADIUS,
    /* 1 % of travel: the stick is at rest, and a smaller swing is noise. */
    SETTLED_RADIUS = 327,
    SETTLED_SQ = SETTLED_RADIUS * SETTLED_RADIUS,
    /* The edge of travel that a deliberate push reaches: 90 %, 80 % and 70 %. */
    EDGE_90_PCT = 29490,
    EDGE_80_PCT = 26213,
    EDGE_70_PCT = 22936,
    /* Axis units per millisecond, summed over two samples, that open a gate. */
    MIN_CROSSING_SPEED = 5000,
    /* How long the stick stays at rest or at the edge before the gate ends. */
    DWELL_MS = 8,
    /* A gate asks for the 90 % edge at first, 80 % from here and 70 % from
     * EDGE_70_FROM_MS. */
    EDGE_80_FROM_MS = 40,
    EDGE_70_FROM_MS = 100,
    /* Growing peaks end a gate only after it has held this long. */
    GROWTH_HOLD_MS = 40,
    /* A peak this much above the one before it counts as growing. */
    PEAK_GROWTH_PCT = 60,
    /* A gate ends after this long without a reversal, */
    QUIET_MS = 40,
    /* and after this long whatever the stick does. */
    MAX_HOLD_MS = 240,
    /* An open gate divides both axes by 64. */
    GATE_ATTENUATION_SHIFT = 6,
    /* After a gate the output returns to full scale one shift at a time. */
    RELEASE_STEP_MS = 4,
    RELEASE_MS = GATE_ATTENUATION_SHIFT * RELEASE_STEP_MS,
    /* The interval between trace lines while a gate is open. */
    TRACE_MS = 10
};

/* The bit of trace_flags that asks for a line at each decision of this filter. */
enum { TRACE_REBOUND = 1 };

/* A macro, so that the arguments are worked out only when the line is wanted. */
#define rb_trace(...)                                                                              \
    do {                                                                                           \
        if (trace_flags & TRACE_REBOUND)                                                           \
            trace_output(__VA_ARGS__);                                                             \
    } while (0)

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
    return next * next <= square ? next : root;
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
    if (elapsed > UINT16_MAX)
        return UINT16_MAX;
    return elapsed;
}

/* A fast release can skip the center entirely between two successive samples.
 * Project the origin onto the segment, clamping to the nearest endpoint. */
static inline unsigned closest_square(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    int64_t dx = (int64_t)x1 - x0, dy = (int64_t)y1 - y0;
    int64_t length_sq = dx * dx + dy * dy;
    if (!length_sq)
        return (int64_t)x0 * x0 + (int64_t)y0 * y0;
    int64_t projection = -(x0 * dx + y0 * dy);
    if (projection < 0)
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

static inline bool changed_sign(int32_t a, int32_t b)
{
    return (a > 0 && b < 0) || (a < 0 && b > 0);
}

/* One reading of a stick and what the filter measures in it. */
typedef struct {
    int x, y;
    /* x * x + y * y, held at INT32_MAX in the one corner that exceeds it. */
    int32_t square;
    uint16_t radius;
    /* The stick reached the center with this reading, or passed it since the last one. */
    bool crossing;
} Sample;

/* The radius comes from estimate_nonzero(), not from an exact square root. */
static inline Sample measure(int x, int y)
{
    /* Only the corner (-32768, -32768) is above INT32_MAX. */
    uint32_t distance = distance_sq(x, y);
    int32_t square = distance > INT32_MAX ? INT32_MAX : (int32_t)distance;
    uint32_t root = square ? estimate_nonzero(square) : 0;
    uint16_t radius = root > UINT16_MAX ? UINT16_MAX : root;
    return (Sample){.x = x, .y = y, .square = square, .radius = radius};
}

/* Sets sample->crossing and returns the letter for the trace: C marks a sample
 * inside the center, X a crossing between samples. */
static inline char detect_crossing(const ReboundStick *stick, Sample *sample, int32_t previous)
{
    sample->crossing = false;
    if (sample->square <= CENTER_SQ && previous > CENTER_SQ) {
        sample->crossing = true;
        return 'C';
    }
    if (previous > CENTER_SQ && sample->square > CENTER_SQ) {
        bool cross_x = changed_sign(stick->x, sample->x);
        bool cross_y = changed_sign(stick->y, sample->y);
        if (cross_x || cross_y) {
            uint32_t nearest = closest_square(stick->x, stick->y, sample->x, sample->y);
            if (nearest <= CENTER_SQ) {
                sample->crossing = true;
                return 'X';
            }
        }
    }
    return '-';
}

/* Suppress a fast return through the center until the stick settles or
 * a deliberate new movement breaks the gate. The first sample has no history. */
static inline bool begin_gate(ReboundStick *stick, char event, const Sample *sample,
                              const char *label)
{
    uint16_t radius = sample->radius;
    if (stick->gate.active) {
        rb_trace("RB%s NO%c%c r%u s%ld", label, event, 'B', trace_percent(radius),
                 (int32_t)stick->gate.held_ms);
        return false;
    }
    int32_t speed = (int32_t)(stick->last_speed + stick->speed);
    if (!stick->last_speed) {
        rb_trace("RB%s NO%c%c r%u s%ld", label, event, 'I', trace_percent(radius), stick->speed);
        return false;
    }
    if (speed > MIN_CROSSING_SPEED) {
        stick->gate.active = true;
        stick->gate.held_ms = 0;
        stick->gate.settled_ms = 0;
        stick->gate.edge_ms = 0;
        stick->release_ms = 0;
        stick->gate.next_log_ms = TRACE_MS;
        stick->gate.outside = sample->square > CENTER_SQ;
        stick->gate.peak = stick->gate.outside ? radius : 0;
        stick->gate.last_peak = 0;
        stick->gate.quiet_ms = 0;
        stick->gate.last_radius = radius;
        stick->gate.valley = radius;
        stick->gate.crest = radius;
        stick->gate.growth = 0;
        stick->gate.direction = 0;
        rb_trace("RB%s IN%c r%u s%ld", label, event, trace_percent(radius), speed);
        return true;
    }
    rb_trace("RB%s NO%c%c r%u s%ld", label, event, 'S', trace_percent(radius), speed);
    return false;
}

static inline void end_gate(ReboundStick *stick)
{
    stick->gate.active = false;
    stick->gate.held_ms = 0;
    stick->gate.settled_ms = 0;
    stick->gate.edge_ms = 0;
    stick->release_ms = RELEASE_MS;
    stick->gate.next_log_ms = 0;
    stick->gate.peak = stick->gate.last_peak = stick->gate.quiet_ms = 0;
    stick->gate.last_radius = stick->gate.valley = stick->gate.crest = 0;
    stick->gate.outside = false;
    stick->gate.growth = 0;
    stick->gate.direction = 0;
}

static inline bool finish_peak(ReboundStick *stick, const char *label)
{
    uint16_t peak = stick->gate.peak, previous = stick->gate.last_peak;
    bool growing = false;
    if (peak >= CENTER_RADIUS) {
        if (previous >= CENTER_RADIUS) {
            if (peak > previous + previous * PEAK_GROWTH_PCT / 100u) {
                if (stick->gate.growth != UINT8_MAX)
                    ++stick->gate.growth;
            } else {
                stick->gate.growth = 0;
            }
        }
        rb_trace("RB%s PK p%u c%u n%u", label, trace_percent(previous), trace_percent(peak),
                 stick->gate.growth);
        growing = stick->gate.growth > 0;
        stick->gate.last_peak = peak;
    } else {
        stick->gate.growth = 0;
    }
    stick->gate.peak = 0;
    stick->gate.outside = false;
    return growing;
}

/* A reversal larger than the noise floor restarts the quiet interval. */
static inline void track_reversal(ReboundStick *stick, uint16_t radius, const char *label)
{
    if (!stick->gate.direction) {
        if (radius > stick->gate.last_radius) {
            stick->gate.direction = 1;
            stick->gate.valley = stick->gate.last_radius;
            stick->gate.crest = radius;
            stick->gate.last_radius = radius;
        } else if (radius < stick->gate.last_radius) {
            stick->gate.direction = -1;
            stick->gate.crest = stick->gate.last_radius;
            stick->gate.valley = radius;
            stick->gate.last_radius = radius;
        } else {
            stick->gate.last_radius = radius;
        }
    } else if (stick->gate.direction > 0) {
        if (radius > stick->gate.crest) {
            stick->gate.crest = radius;
            stick->gate.last_radius = radius;
        } else if (stick->gate.crest > (unsigned)radius + SETTLED_RADIUS) {
            uint16_t swing =
                stick->gate.crest > stick->gate.valley ? stick->gate.crest - stick->gate.valley : 0;
            stick->gate.direction = -1;
            stick->gate.valley = radius;
            stick->gate.last_radius = radius;
            if (swing > SETTLED_RADIUS) {
                stick->gate.quiet_ms = 0;
                rb_trace("RB%s OS a%u", label, trace_percent(swing));
            }
        } else {
            stick->gate.last_radius = radius;
        }
    } else if (radius < stick->gate.valley) {
        stick->gate.valley = radius;
        stick->gate.last_radius = radius;
    } else if (radius > (unsigned)stick->gate.valley + SETTLED_RADIUS) {
        stick->gate.direction = 1;
        stick->gate.crest = radius;
        stick->gate.last_radius = radius;
    } else {
        stick->gate.last_radius = radius;
    }
}

/* Why a gate ends. The values are the letters that the "OUT" trace line shows. */
typedef enum {
    GATE_HOLDS = 0,
    GATE_SETTLED = 'S',
    GATE_AT_EDGE = 'U',
    GATE_GROWING = 'O',
    GATE_QUIET = 'Q',
    GATE_TIMED_OUT = 'T'
} GateExit;

/* Decides whether the gate ends on this sample. update_gate() has advanced the
 * timers by then. The first reason that holds is the one reported. */
static inline GateExit gate_exit(const ReboundStick *stick, bool growing, unsigned elapsed)
{
    if (stick->gate.settled_ms >= DWELL_MS)
        return GATE_SETTLED;
    if (stick->gate.edge_ms >= DWELL_MS)
        return GATE_AT_EDGE;
    if (growing && elapsed >= GROWTH_HOLD_MS)
        return GATE_GROWING;
    if (stick->gate.quiet_ms >= QUIET_MS)
        return GATE_QUIET;
    if (elapsed >= MAX_HOLD_MS)
        return GATE_TIMED_OUT;
    return GATE_HOLDS;
}

static inline void update_gate(ReboundStick *stick, const Sample *sample, bool started, uint16_t ms,
                               const char *label)
{
    int32_t square = sample->square;
    uint16_t radius = sample->radius;
    int32_t edge_sq;
    if (stick->gate.held_ms < EDGE_80_FROM_MS)
        edge_sq = EDGE_90_PCT * EDGE_90_PCT;
    else if (stick->gate.held_ms >= EDGE_70_FROM_MS)
        edge_sq = EDGE_70_PCT * EDGE_70_PCT;
    else
        edge_sq = EDGE_80_PCT * EDGE_80_PCT;

    stick->gate.quiet_ms = add_ms(stick->gate.quiet_ms, ms);
    if (square <= SETTLED_SQ)
        stick->gate.settled_ms += ms;
    else
        stick->gate.settled_ms = 0;

    bool growing = false;
    if (!started) {
        if (sample->crossing && stick->gate.outside)
            growing = finish_peak(stick, label);
        if (square > CENTER_SQ) {
            stick->gate.outside = true;
            if (radius > stick->gate.peak)
                stick->gate.peak = radius;
        }
    }
    track_reversal(stick, radius, label);

    /* A stick that has settled ends the gate, and its edge timer is left alone. */
    if (stick->gate.settled_ms < DWELL_MS) {
        if (square >= edge_sq)
            stick->gate.edge_ms += ms;
        else
            stick->gate.edge_ms = 0;
    }
    unsigned elapsed = (unsigned)stick->gate.held_ms + ms;
    GateExit reason = gate_exit(stick, growing, elapsed);

    uint16_t next = stick->gate.next_log_ms;
    if (elapsed > UINT16_MAX)
        stick->gate.held_ms = UINT16_MAX;
    else
        stick->gate.held_ms = elapsed;

    if (reason != GATE_HOLDS) {
        rb_trace(log_rb_out, label, (char)reason, stick->gate.held_ms, trace_percent(radius));
        end_gate(stick);
    } else if (stick->gate.held_ms >= next) {
        rb_trace(log_rb_gate, label, stick->gate.held_ms, trace_percent(radius),
                 sample->x * 100 / INT16_MAX, sample->y * 100 / INT16_MAX);
        do {
            stick->gate.next_log_ms += TRACE_MS;
        } while (stick->gate.next_log_ms <= stick->gate.held_ms);
    }
}

static inline void release_tick(ReboundStick *stick, uint16_t ms)
{
    uint16_t delay = stick->release_ms;
    stick->release_ms = ms >= delay ? 0 : delay - ms;
}

static inline uint16_t release_shift(uint16_t delay)
{
    uint16_t shift = (delay + RELEASE_STEP_MS - 1u) / RELEASE_STEP_MS;
    if (shift > GATE_ATTENUATION_SHIFT)
        shift = GATE_ATTENUATION_SHIFT;
    return shift;
}

static inline void release_sample(ReboundStick *stick, int x, int y, int16_t *out_x, int16_t *out_y,
                                  uint16_t ms)
{
    uint16_t shift = release_shift(stick->release_ms);
    *out_x = (int16_t)(x >> shift);
    *out_y = (int16_t)(y >> shift);
    release_tick(stick, ms);
}

void rebound_init(Rebound *rebound)
{
    if (rebound)
        memset(rebound, 0, sizeof *rebound);
}

RAM_CODE void rebound_filter(ReboundStick *stick, int16_t *out_x, int16_t *out_y, const char *label,
                             uint16_t ms)
{
    int x = *out_x, y = *out_y;
    int32_t previous = stick->radius_sq;
    Sample sample = measure(x, y);
    char event = detect_crossing(stick, &sample, previous);

    if (!ms)
        ms = 1;
    int vx = (x - stick->x) / ms;
    int vy = (y - stick->y) / ms;
    uint32_t velocity = distance_sq(vx, vy);
    stick->speed = velocity ? (int32_t)estimate_nonzero(velocity) : 0;

    bool started = false;
    if (sample.crossing)
        started = begin_gate(stick, event, &sample, label);
    stick->last_speed = stick->speed;

    /* Export the gate state on entry, even when this sample closes it. */
    bool active = stick->gate.active;
    if (active) {
        update_gate(stick, &sample, started, ms, label);
        if (stick->gate.active) {
            *out_x = (int16_t)(x >> GATE_ATTENUATION_SHIFT);
            *out_y = (int16_t)(y >> GATE_ATTENUATION_SHIFT);
        } else {
            uint16_t shift = 0;
            if (stick->release_ms)
                shift = release_shift(stick->release_ms);
            *out_x = (int16_t)(x >> shift);
            *out_y = (int16_t)(y >> shift);
            release_tick(stick, ms);
        }
    } else if (stick->release_ms) {
        release_sample(stick, x, y, out_x, out_y, ms);
    } else {
        *out_x = (int16_t)x;
        *out_y = (int16_t)y;
        stick->free_x = x;
        stick->free_y = y;
        stick->gate.held_ms = 0;
        stick->gate.settled_ms = 0;
        stick->gate.edge_ms = 0;
    }

    stick->radius_sq = sample.square;
    stick->x = (int16_t)x;
    stick->y = (int16_t)y;
}

RAM_CODE void rebound_apply(Rebound *rebound, int16_t *axes, uint16_t ms)
{
    if (!rebound || !axes)
        return;
    rebound_filter(&rebound->stick[0], axes, axes + 1, left_label, ms);
    rebound_filter(&rebound->stick[1], axes + 2, axes + 3, right_label, ms);
}
