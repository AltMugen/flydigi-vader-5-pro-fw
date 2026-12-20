#ifndef MAIN_INPUT_AXES_H
#define MAIN_INPUT_AXES_H

#include "base/frame.h"
#include "input/calibration.h"
#include "input/stick.h"
#include "input/triggers.h"
#include <stdbool.h>
#include <stdint.h>

/* What the pipeline keeps from one sample to the next. Only axes.c has one;
 * the type is here for the tests, which find its fields by name. */
typedef struct {
    StickCalibration sticks; /* the triggers' ranges too */
    TriggerGuard guard;
    TriggerStops stops;
} AxisState;

/* What the caller decides for each sample. */
typedef struct {
    /* The centers follow where the sticks rest. */
    bool auto_center;
    /* Correct the stick to a circle. */
    bool clamp_left, clamp_right;
    /* A calibration session runs: the sticks are measured and not shaped. */
    bool calibrating;
} AxisOptions;

/* Starts from the built-in limits; axes_load() replaces them with stored ones. */
void axes_init(void);

/* Turns the smoothed readings of the sticks and triggers into the positions
 * in out, and answers with those of the triggers, which also say whether each
 * is an analog reading. */
TriggerValues axes_update(uint16_t ms, const RawAxes *raw, const AxisOptions *options,
                          Controls *out);

void axes_load(const StickRecord *record);
/* Writes the limits the pipeline works with into the record. The signature
 * and the revision are the caller's. */
void axes_store(StickRecord *record);

/* A calibration run of the sticks. Finishing one takes the limits it has
 * found and the trigger ranges given here; cancelling one restores the
 * centers from before. */
void axes_begin_run(void);
void axes_finish_run(TriggerRange left, TriggerRange right);
void axes_cancel_run(void);

/* What the pipeline works with now; axes_trigger_ranges() gives an array
 * indexed by Side. */
const AxisLimits *axes_limits(void);
const TriggerRange *axes_trigger_ranges(void);
const StickRun *axes_run(void);

#endif
