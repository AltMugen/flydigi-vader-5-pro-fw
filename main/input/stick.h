#ifndef MAIN_STICK_H
#define MAIN_STICK_H

#include "base/side.h"
#include "input/rebound.h"
#include <stdint.h>

/* One window of samples of an axis that is expected to be at rest: their sum
 * and spread, and how many are still to come. */
typedef struct {
    int32_t sum, minimum, maximum;
    uint16_t remaining;
    uint8_t started;
} CenterWindow;

/* Follows where the sticks rest. An axis whose window stayed within the
 * tolerance takes the window's mean as its center. */
typedef struct {
    /* Samples in a window, and the widest spread in ADC counts that still
     * counts as rest. stick_init() sets both. */
    uint16_t window;
    int32_t tolerance;
    CenterWindow axis[STICK_AXES];
    /* The centers follow the sticks outside a calibration run, */
    _Bool auto_center;
    /* unless a bit is set here: bit 0 is the left stick, bit 1 the right. */
    uint8_t disabled;
} CenterTracker;

/* The travel of the four axes in ADC counts, in the order LX, LY, RX, RY. */
typedef struct {
    int32_t minimum[STICK_AXES], maximum[STICK_AXES], center[STICK_AXES];
} AxisLimits;

/* The readings of a trigger at rest and at its full pull, in ADC counts. */
typedef struct {
    uint16_t minimum, maximum;
} TriggerRange;

/* A calibration run, from stick_begin() to stick_finish() or stick_cancel(). */
typedef struct {
    uint32_t active;
    /* The lowest and the highest reading of each axis during the run. */
    int32_t low[STICK_AXES], high[STICK_AXES];
    /* The centers from before the run, for the axes that find no new one and
     * for a cancelled run. */
    int32_t saved[STICK_AXES];
    /* Set for an axis once the run has found its center. */
    uint8_t centered[STICK_AXES];
} StickRun;

typedef struct {
    AxisLimits limits;
    TriggerRange trigger[SIDES];
    CenterTracker tracker;
    StickRun run;
    /* The travel on each side of the center, in ADC counts, that scales an
     * axis whose limits are not usable. */
    int32_t default_range;
    Rebound rebound;
    /* The last output of each axis, for the jitter band. */
    int16_t previous[STICK_AXES];
    /* Kept from the factory image, unused: follows run.active and is never read. */
    uint32_t previous_state;
} StickCalibration;

static inline void reset_axis(CenterWindow *axis, uint16_t window)
{
    axis->sum = 0;
    axis->minimum = 0;
    axis->maximum = 0;
    axis->remaining = window;
    axis->started = 0;
}

static inline void reset_windows(CenterTracker *tracker)
{
    for (unsigned i = 0; i < STICK_AXES; ++i)
        reset_axis(&tracker->axis[i], tracker->window);
}

uint8_t stick_near_center(const StickCalibration *cal, unsigned axis, int32_t value);
void stick_init(StickCalibration *cal);
void stick_load(StickCalibration *cal, const int32_t *minimum, const int32_t *maximum,
                const int32_t *center, uint8_t mask);
void stick_begin(StickCalibration *cal);
void stick_finish(StickCalibration *cal);
void stick_cancel(StickCalibration *cal);
void stick_centered(const StickCalibration *cal, uint8_t *centered);
void stick_auto_center(StickCalibration *cal, uint8_t enabled);
void stick_center_mask(StickCalibration *cal, uint8_t mask);
void trigger_load(StickCalibration *cal, uint16_t lt_min, uint16_t lt_max, uint16_t rt_min,
                  uint16_t rt_max);
void trigger_limits(const StickCalibration *cal, uint16_t *lt_min, uint16_t *lt_max,
                    uint16_t *rt_min, uint16_t *rt_max);
void stick_limits(const StickCalibration *cal, int32_t *minimum, int32_t *maximum, int32_t *center,
                  int32_t *low, int32_t *high);

#endif
