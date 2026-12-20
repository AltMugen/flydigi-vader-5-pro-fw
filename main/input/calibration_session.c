#include "input/calibration_session.h"
#include "input/calibration.h"
#include "input/inputs.h"
#include "input/magnet_compensation.h"
#include "input/stick_pipeline.h"
#include "input/stick_shape.h"
#include "base/trace.h"
#include "base/ram_code.h"
#include <string.h>

static const int16_t zero_bias[3] = {0};

/* The raw travel an axis or a trigger has to show before it counts as
 * covered. */
enum { MIN_SPAN = 10000 };

/* A session that is not ended by then is cancelled. */
enum { CAL_TIMEOUT_MS = 60000 };

Calibration calibration;
/* What the request functions ask the next update for, in the order the
 * update looks at them. */
typedef enum {
    REQUEST_CANCEL,
    REQUEST_FACTORY_BEGIN,
    REQUEST_FACTORY_END,
    REQUEST_TOGGLE, /* begin a user's session, or accept the one that runs */
    REQUEST_END,
    REQUEST_COUNT
} Request;

/* Set by the request functions and taken by the update. Each request is a
 * byte of its own and not a bit of a mask, so that setting one is a single
 * store and cannot lose another. */
static volatile bool requested[REQUEST_COUNT];
static GyroRecord learned_bias;

void request_calibration(void)
{
    requested[REQUEST_TOGGLE] = true;
}

void request_calibration_end(void)
{
    requested[REQUEST_END] = true;
}

void request_factory_calibration(void)
{
    requested[REQUEST_FACTORY_BEGIN] = true;
}

void request_factory_end(void)
{
    requested[REQUEST_FACTORY_END] = true;
}

void request_calibration_cancel(void)
{
    requested[REQUEST_CANCEL] = true;
}

bool calibration_active(void)
{
    return calibration.mode != CAL_IDLE;
}

static bool take_request(Request request)
{
    if (!requested[request])
        return false;
    requested[request] = false;
    return true;
}

static void begin_session(void)
{
    trace_log("mbx A CalBeg");
    trigger_guard_init(&calibration.guard);
    stick_begin(&calibration.sticks);
    calibration.lt_min = calibration.rt_min = UINT16_MAX;
    calibration.lt_max = calibration.rt_max = 0;
    calibration.coverage = 0;
    memset(calibration.center_logged, 0, sizeof calibration.center_logged);
    gyro_offsets(&calibration.gyro, calibration.bias, calibration.accel);
    calibration.mode = CAL_USER;
    calibration.remaining_ms = CAL_TIMEOUT_MS;
    calibration_indicate(1);
    calibration_cue();
    trace_log("cal enter");
    queue_notice("CAL_BEGIN");
}

/* How every session ends, whether it was accepted, cancelled or timed out:
 * the pipeline runs again, the indication goes off and the cue plays. */
static void end_session(void)
{
    calibration.mode = CAL_IDLE;
    calibration.remaining_ms = 0;
    calibration_indicate(0);
    calibration_cue();
}

static void cancel_session(void)
{
    stick_cancel(&calibration.sticks);
    if (calibration.mode == CAL_FACTORY) {
        gyro_end(&calibration.gyro);
        if (calibration.had_bias)
            gyro_load(&calibration.gyro, calibration.saved_bias, calibration.saved_accel);
        else
            gyro_reset(&calibration.gyro);
    } else {
        gyro_load(&calibration.gyro, calibration.bias, calibration.accel);
    }
    end_session();
    trace_log("cal timeout");
    queue_notice("CAL_TIMEOUT");
}

static void finish_session(void)
{
    trace_log("mbx A CalEnd");
    stick_finish(&calibration.sticks);
    if (calibration.lt_min < calibration.lt_max || calibration.rt_min < calibration.rt_max) {
        const TriggerRange *old = trigger_ranges(&calibration.sticks);
        TriggerRange left = old[LEFT], right = old[RIGHT];
        if (calibration.lt_min < calibration.lt_max)
            left = (TriggerRange){calibration.lt_min, calibration.lt_max};
        if (calibration.rt_min < calibration.rt_max)
            right = (TriggerRange){calibration.rt_min, calibration.rt_max};
        trigger_load(&calibration.sticks, left, right);
    }
    save_stick_calibration();
    save_gyro_calibration();
    end_session();
    queue_notice("CAL_END");

    const AxisLimits *limits = stick_limits(&calibration.sticks);
    trace_log("cal exit");
    trace_log("cL %d %d", limits->center[0], limits->center[1]);
    trace_log("cR %d %d", limits->center[2], limits->center[3]);
    trace_log("mnL %d %d", limits->minimum[0], limits->minimum[1]);
    trace_log("mxL %d %d", limits->maximum[0], limits->maximum[1]);
    trace_log("mnR %d %d", limits->minimum[2], limits->minimum[3]);
    trace_log("mxR %d %d", limits->maximum[2], limits->maximum[3]);
}

static inline void toggle_calibration(void)
{
    switch (calibration.mode) {
        case CAL_IDLE:
            begin_session();
            break;
        case CAL_USER:
            finish_session();
            break;
        case CAL_FACTORY:
            break;
    }
}

static inline void begin_factory(void)
{
    if (calibration.mode != CAL_IDLE)
        cancel_session();
    calibration.had_bias = gyro_ready(&calibration.gyro);
    gyro_offsets(&calibration.gyro, calibration.saved_bias, calibration.saved_accel);
    begin_session();
    calibration.mode = CAL_FACTORY;
    gyro_load(&calibration.gyro, zero_bias, zero_bias);
    gyro_begin(&calibration.gyro);
    queue_notice("FACT_CAL_BEGIN");
}

static inline void accept_factory(void)
{
    stick_finish(&calibration.sticks);
    trigger_load(&calibration.sticks, (TriggerRange){calibration.lt_min, calibration.lt_max},
                 (TriggerRange){calibration.rt_min, calibration.rt_max});

    StickRecord record = {.signature = STICK_SIGNATURE};
    const AxisLimits *limits = stick_limits(&calibration.sticks);
    memcpy(record.minimum, limits->minimum, sizeof record.minimum);
    memcpy(record.maximum, limits->maximum, sizeof record.maximum);
    memcpy(record.center, limits->center, sizeof record.center);
    const TriggerRange *trigger = trigger_ranges(&calibration.sticks);
    record.lt_min = trigger[LEFT].minimum;
    record.lt_max = trigger[LEFT].maximum;
    record.rt_min = trigger[RIGHT].minimum;
    record.rt_max = trigger[RIGHT].maximum;
    calibration_save(CALIBRATION_STICKS, &record, sizeof record);
}

static inline void end_factory(void)
{
    if (calibration.mode != CAL_FACTORY) {
        calibration_factory_result(FACTORY_STATUS_NOT_RUNNING, FACTORY_ERROR_NONE, 0, 0, 0);
        return;
    }

    const StickRun *run = stick_run(&calibration.sticks);
    uint8_t mask = 0;
    int complete = 1;
    if ((calibration.coverage & COVERED_ALL) != COVERED_ALL)
        complete = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        if (run->centered[i])
            mask |= 1 << i;
        else
            complete = 0;
    }

    uint8_t gyro_ok = gyro_complete(&calibration.gyro);
    gyro_end(&calibration.gyro);
    uint8_t error = FACTORY_ERROR_NONE;
    if (complete && gyro_ok) {
        accept_factory();
    } else {
        stick_cancel(&calibration.sticks);
        if (calibration.had_bias)
            gyro_load(&calibration.gyro, calibration.saved_bias, calibration.saved_accel);
        else
            gyro_reset(&calibration.gyro);

        if (!complete)
            error |= FACTORY_ERROR_TRAVEL;
        if (!gyro_ok)
            error |= FACTORY_ERROR_GYRO;
    }

    end_session();
    queue_notice("FACT_CAL_END %u", error);
    calibration_factory_result(FACTORY_STATUS_OK, error, calibration.coverage, mask, gyro_ok);
}

static inline void handle_requests(void)
{
    if (take_request(REQUEST_CANCEL)) {
        if (calibration.mode != CAL_IDLE)
            cancel_session();
    }
    if (take_request(REQUEST_FACTORY_BEGIN))
        begin_factory();
    if (take_request(REQUEST_FACTORY_END))
        end_factory();
    if (take_request(REQUEST_TOGGLE))
        toggle_calibration();
    if (take_request(REQUEST_END)) {
        if (calibration.mode == CAL_USER)
            finish_session();
    }
}

static inline int trigger_position(int value, int finish, int start)
{
    enum { LOWER_MARGIN = 3400, UPPER_MARGIN = 800 };
    int low, high;
    int inverted;
    if (finish <= start) {
        low = finish;
        high = start;
        inverted = 0;
    } else {
        low = start;
        high = finish;
        inverted = 1;
    }

    int span = high - low;
    int position = 0;
    if (span <= LOWER_MARGIN + UPPER_MARGIN) {
        /* Overlapping margins leave only the midpoint as a switch. */
        if (value < (low + high) / 2)
            return inverted ? 255 : 0;
        return inverted ? 0 : 255;
    }

    span -= LOWER_MARGIN + UPPER_MARGIN;
    if (value < low)
        value = low;
    if (value > high)
        value = high;
    int travel = value - low - LOWER_MARGIN;
    if (travel > 0)
        position = travel >= span ? 255 : (int)((unsigned)travel * 255 / span);
    return inverted ? 255 - position : position;
}

static inline int16_t invert_axis(int16_t value)
{
    return (int16_t)(value == INT16_MIN ? INT16_MAX : -value);
}

static inline void process_axes(Inputs *inputs, uint16_t ms, const CalibrationOptions *options)
{
    Controls *out = &inputs->controls;
    int16_t sticks[4] = {(int16_t)inputs->axes.lx, (int16_t)inputs->axes.ly,
                         (int16_t)inputs->axes.rx, (int16_t)inputs->axes.ry};
    int16_t filtered[4] = {0};
    bool idle[2] = {true, true};

    if (calibration.mode != CAL_IDLE) {
        if (calibration.lt_min > inputs->axes.lt)
            calibration.lt_min = inputs->axes.lt;
        if (calibration.lt_max < inputs->axes.lt)
            calibration.lt_max = inputs->axes.lt;
        if (calibration.rt_min > inputs->axes.rt)
            calibration.rt_min = inputs->axes.rt;
        if (calibration.rt_max < inputs->axes.rt)
            calibration.rt_max = inputs->axes.rt;
    }

    const TriggerRange *range = trigger_ranges(&calibration.sticks);
    uint8_t lt = trigger_position(inputs->axes.lt, range[LEFT].maximum, range[LEFT].minimum);
    uint8_t rt = trigger_position(inputs->axes.rt, range[RIGHT].maximum, range[RIGHT].minimum);
    TriggerValues triggers =
        trigger_stops(&calibration.stops, out->buttons.lt, lt, out->buttons.rt, rt);
    inputs->left_analog = triggers.left_analog;
    inputs->right_analog = triggers.right_analog;
    out->lt = triggers.left;
    out->rt = triggers.right;

    if (calibration.mode == CAL_IDLE) {
        trigger_guard_update(&calibration.guard, sticks, out->lt, out->rt, inputs->left_analog,
                             inputs->right_analog, ms, idle);
        stick_center_mask(&calibration.sticks, (!idle[0]) | (!idle[1] << 1));
    } else {
        trigger_guard_init(&calibration.guard);
        stick_center_mask(&calibration.sticks, 0);
    }

    stick_auto_center(&calibration.sticks, options->auto_center);
    process_sticks(&calibration.sticks, sticks, filtered, ms);
    if (calibration.mode == CAL_IDLE) {
        stick_apply_radius(options->clamp_left, options->clamp_right, filtered);
        if (inputs->left_analog)
            compensate_left(out->lt, filtered, filtered + 1);
        if (inputs->right_analog)
            compensate_right(out->rt, filtered + 2, filtered + 3);
    }

    out->sticks[0] = invert_axis(filtered[0]);
    out->sticks[1] = invert_axis(filtered[1]);
    out->sticks[2] = filtered[2];
    out->sticks[3] = filtered[3];
    out->axes_valid = 1;
}

/* A bias learned at rest raises the record's revision, up to its limit. */
static inline void store_bias(void)
{
    const GyroRecord *old = gyro_record();
    uint16_t revision = 1;
    if (old->signature == GYRO_SIGNATURE) {
        revision = old->revision;
        if (revision != UINT16_MAX)
            ++revision;
    }
    calibration_write_gyro(&learned_bias, revision);
}

static inline uint8_t process_motion(Inputs *inputs, uint16_t ms)
{
    int16_t gyro[3], accel[3], out_gyro[3], out_accel[3];
    for (unsigned i = 0; i < 3; ++i)
        gyro[i] = inputs->gyro[i];
    for (unsigned i = 0; i < 3; ++i)
        accel[i] = inputs->accel[i];

    gyro_process(&calibration.gyro, gyro, accel, out_gyro, out_accel, ms);
    if (gyro_take_change(&calibration.gyro) && !calibration.gyro_saved) {
        calibration.gyro_saved = 1;
        store_bias();
    }

    GyroRecord record = {0};
    record.signature = gyro_ready(&calibration.gyro) ? GYRO_SIGNATURE : 0;
    record.revision = gyro_adjustments(&calibration.gyro);
    gyro_offsets(&calibration.gyro, record.bias, record.accel);
    publish_gyro(&record);

    for (unsigned i = 0; i < 3; ++i)
        inputs->controls.gyro[i] = out_gyro[i];
    for (unsigned i = 0; i < 3; ++i)
        inputs->controls.accel[i] = out_accel[i];
    return gyro_ready(&calibration.gyro);
}

static inline uint16_t axis_distance(int16_t value)
{
    uint16_t magnitude = value;
    if (value < 0)
        magnitude = -magnitude;
    return magnitude;
}

static inline int detect_activity(const Controls *out)
{
    if (out->buttons_valid) {
        uint32_t buttons = out->buttons.mask;
        if (!calibration.buttons_seen || buttons != calibration.previous_buttons) {
            calibration.previous_buttons = buttons;
            calibration.buttons_seen = 1;
            return 1;
        }
    }
    if (out->axes_valid) {
        if (axis_distance(out->sticks[0]) > 24576 || axis_distance(out->sticks[1]) > 24576 ||
            axis_distance(out->sticks[2]) > 24576 || axis_distance(out->sticks[3]) > 24576)
            return 1;
    }
    return 0;
}

static inline void update_coverage(uint16_t ms)
{
    if (calibration.remaining_ms <= ms) {
        cancel_session();
        return;
    }
    calibration.remaining_ms -= ms;

    uint8_t coverage = calibration.coverage;
    const StickRun *run = stick_run(&calibration.sticks);
    for (unsigned i = 0; i < 4; ++i) {
        uint8_t bit = COVERED_LX << i;
        if (coverage & bit)
            continue;
        if (run->high[i] <= run->low[i])
            continue;
        if (run->high[i] - run->low[i] >= MIN_SPAN)
            coverage |= bit;
    }

    if (!(coverage & COVERED_LT) && calibration.lt_max > calibration.lt_min &&
        (unsigned)(calibration.lt_max - calibration.lt_min) >= MIN_SPAN)
        coverage |= COVERED_LT;
    if (!(coverage & COVERED_RT) && calibration.rt_max > calibration.rt_min &&
        (unsigned)(calibration.rt_max - calibration.rt_min) >= MIN_SPAN)
        coverage |= COVERED_RT;
    calibration.coverage = coverage;

    for (unsigned i = 0; i < 4; ++i) {
        if (run->centered[i] && !calibration.center_logged[i]) {
            trace_log("cvg%u %d", i, stick_limits(&calibration.sticks)->center[i]);
            calibration.center_logged[i] = 1;
        }
    }
}

RAM_CODE void calibration_update(uint16_t ms, Inputs *inputs, const CalibrationOptions *options)
{
    handle_requests();
    if (!ms)
        ms = 1;

    if (inputs) {
        if (inputs->axes_valid)
            process_axes(inputs, ms, options);
        inputs->controls.imu_valid = inputs->imu_valid ? process_motion(inputs, ms) : 0;
        inputs->changed = detect_activity(&inputs->controls);
    }

    if (calibration.mode != CAL_IDLE)
        update_coverage(ms);
}
