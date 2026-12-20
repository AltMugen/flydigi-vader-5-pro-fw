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

AxisState axis_state;
static CalibrationSession session;

void request_calibration(void)
{
    session.requested[CAL_REQUEST_TOGGLE] = true;
}

void request_calibration_end(void)
{
    session.requested[CAL_REQUEST_END] = true;
}

void request_factory_calibration(void)
{
    session.requested[CAL_REQUEST_FACTORY_BEGIN] = true;
}

void request_factory_end(void)
{
    session.requested[CAL_REQUEST_FACTORY_END] = true;
}

void request_calibration_cancel(void)
{
    session.requested[CAL_REQUEST_CANCEL] = true;
}

/* A session that has not begun must not look like one that has seen the
 * triggers: the smallest reading so far starts at the top. */
void calibration_session_init(void)
{
    session.rt_min = session.lt_min = UINT16_MAX;
}

bool calibration_active(void)
{
    return session.mode != CAL_IDLE;
}

static bool take_request(CalibrationRequest request)
{
    if (!session.requested[request])
        return false;
    session.requested[request] = false;
    return true;
}

static void begin_session(void)
{
    trace_log("mbx A CalBeg");
    trigger_guard_init(&axis_state.guard);
    stick_begin(&axis_state.sticks);
    session.lt_min = session.rt_min = UINT16_MAX;
    session.lt_max = session.rt_max = 0;
    session.coverage = 0;
    memset(session.center_logged, 0, sizeof session.center_logged);
    gyro_offsets(&axis_state.gyro, session.bias, session.accel);
    session.mode = CAL_USER;
    session.remaining_ms = CAL_TIMEOUT_MS;
    calibration_indicate(1);
    calibration_cue();
    trace_log("cal enter");
    queue_notice("CAL_BEGIN");
}

/* How every session ends, whether it was accepted, cancelled or timed out:
 * the pipeline runs again, the indication goes off and the cue plays. */
static void end_session(void)
{
    session.mode = CAL_IDLE;
    session.remaining_ms = 0;
    calibration_indicate(0);
    calibration_cue();
}

static void cancel_session(void)
{
    stick_cancel(&axis_state.sticks);
    if (session.mode == CAL_FACTORY) {
        gyro_end(&axis_state.gyro);
        if (session.had_bias)
            gyro_load(&axis_state.gyro, session.saved_bias, session.saved_accel);
        else
            gyro_reset(&axis_state.gyro);
    } else {
        gyro_load(&axis_state.gyro, session.bias, session.accel);
    }
    end_session();
    trace_log("cal timeout");
    queue_notice("CAL_TIMEOUT");
}

static void finish_session(void)
{
    trace_log("mbx A CalEnd");
    stick_finish(&axis_state.sticks);
    if (session.lt_min < session.lt_max || session.rt_min < session.rt_max) {
        const TriggerRange *old = trigger_ranges(&axis_state.sticks);
        TriggerRange left = old[LEFT], right = old[RIGHT];
        if (session.lt_min < session.lt_max)
            left = (TriggerRange){session.lt_min, session.lt_max};
        if (session.rt_min < session.rt_max)
            right = (TriggerRange){session.rt_min, session.rt_max};
        trigger_load(&axis_state.sticks, left, right);
    }
    save_stick_calibration();
    save_gyro_calibration();
    end_session();
    queue_notice("CAL_END");

    const AxisLimits *limits = stick_limits(&axis_state.sticks);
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
    switch (session.mode) {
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
    if (session.mode != CAL_IDLE)
        cancel_session();
    session.had_bias = gyro_ready(&axis_state.gyro);
    gyro_offsets(&axis_state.gyro, session.saved_bias, session.saved_accel);
    begin_session();
    session.mode = CAL_FACTORY;
    gyro_load(&axis_state.gyro, zero_bias, zero_bias);
    gyro_begin(&axis_state.gyro);
    queue_notice("FACT_CAL_BEGIN");
}

static inline void accept_factory(void)
{
    stick_finish(&axis_state.sticks);
    trigger_load(&axis_state.sticks, (TriggerRange){session.lt_min, session.lt_max},
                 (TriggerRange){session.rt_min, session.rt_max});

    StickRecord record = {.signature = STICK_SIGNATURE};
    const AxisLimits *limits = stick_limits(&axis_state.sticks);
    memcpy(record.minimum, limits->minimum, sizeof record.minimum);
    memcpy(record.maximum, limits->maximum, sizeof record.maximum);
    memcpy(record.center, limits->center, sizeof record.center);
    const TriggerRange *trigger = trigger_ranges(&axis_state.sticks);
    record.lt_min = trigger[LEFT].minimum;
    record.lt_max = trigger[LEFT].maximum;
    record.rt_min = trigger[RIGHT].minimum;
    record.rt_max = trigger[RIGHT].maximum;
    calibration_save(CALIBRATION_STICKS, &record, sizeof record);
}

static inline void end_factory(void)
{
    if (session.mode != CAL_FACTORY) {
        calibration_factory_result(FACTORY_STATUS_NOT_RUNNING, FACTORY_ERROR_NONE, 0, 0, 0);
        return;
    }

    const StickRun *run = stick_run(&axis_state.sticks);
    uint8_t mask = 0;
    bool complete = true;
    if ((session.coverage & COVERED_ALL) != COVERED_ALL)
        complete = false;
    for (uint8_t i = 0; i < 4; ++i) {
        if (run->centered[i])
            mask |= 1 << i;
        else
            complete = false;
    }

    bool gyro_ok = gyro_complete(&axis_state.gyro);
    gyro_end(&axis_state.gyro);
    uint8_t error = FACTORY_ERROR_NONE;
    if (complete && gyro_ok) {
        accept_factory();
    } else {
        stick_cancel(&axis_state.sticks);
        if (session.had_bias)
            gyro_load(&axis_state.gyro, session.saved_bias, session.saved_accel);
        else
            gyro_reset(&axis_state.gyro);

        if (!complete)
            error |= FACTORY_ERROR_TRAVEL;
        if (!gyro_ok)
            error |= FACTORY_ERROR_GYRO;
    }

    end_session();
    queue_notice("FACT_CAL_END %u", error);
    calibration_factory_result(FACTORY_STATUS_OK, error, session.coverage, mask, gyro_ok);
}

static inline void handle_requests(void)
{
    if (take_request(CAL_REQUEST_CANCEL)) {
        if (session.mode != CAL_IDLE)
            cancel_session();
    }
    if (take_request(CAL_REQUEST_FACTORY_BEGIN))
        begin_factory();
    if (take_request(CAL_REQUEST_FACTORY_END))
        end_factory();
    if (take_request(CAL_REQUEST_TOGGLE))
        toggle_calibration();
    if (take_request(CAL_REQUEST_END)) {
        if (session.mode == CAL_USER)
            finish_session();
    }
}

static inline int trigger_position(int value, int finish, int start)
{
    enum { LOWER_MARGIN = 3400, UPPER_MARGIN = 800 };
    int low, high;
    bool inverted;
    if (finish <= start) {
        low = finish;
        high = start;
        inverted = false;
    } else {
        low = start;
        high = finish;
        inverted = true;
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

    if (session.mode != CAL_IDLE) {
        if (session.lt_min > inputs->axes.lt)
            session.lt_min = inputs->axes.lt;
        if (session.lt_max < inputs->axes.lt)
            session.lt_max = inputs->axes.lt;
        if (session.rt_min > inputs->axes.rt)
            session.rt_min = inputs->axes.rt;
        if (session.rt_max < inputs->axes.rt)
            session.rt_max = inputs->axes.rt;
    }

    const TriggerRange *range = trigger_ranges(&axis_state.sticks);
    uint8_t lt = trigger_position(inputs->axes.lt, range[LEFT].maximum, range[LEFT].minimum);
    uint8_t rt = trigger_position(inputs->axes.rt, range[RIGHT].maximum, range[RIGHT].minimum);
    TriggerValues triggers =
        trigger_stops(&axis_state.stops, out->buttons.lt, lt, out->buttons.rt, rt);
    inputs->left_analog = triggers.left_analog;
    inputs->right_analog = triggers.right_analog;
    out->lt = triggers.left;
    out->rt = triggers.right;

    if (session.mode == CAL_IDLE) {
        trigger_guard_update(&axis_state.guard, sticks, out->lt, out->rt, inputs->left_analog,
                             inputs->right_analog, ms, idle);
        stick_center_mask(&axis_state.sticks, (!idle[0]) | (!idle[1] << 1));
    } else {
        trigger_guard_init(&axis_state.guard);
        stick_center_mask(&axis_state.sticks, 0);
    }

    stick_auto_center(&axis_state.sticks, options->auto_center);
    process_sticks(&axis_state.sticks, sticks, filtered, ms);
    if (session.mode == CAL_IDLE) {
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

static inline bool process_motion(Inputs *inputs, uint16_t ms)
{
    int16_t gyro[3], accel[3], out_gyro[3], out_accel[3];
    for (unsigned i = 0; i < 3; ++i)
        gyro[i] = inputs->gyro[i];
    for (unsigned i = 0; i < 3; ++i)
        accel[i] = inputs->accel[i];

    gyro_process(&axis_state.gyro, gyro, accel, out_gyro, out_accel, ms);
    if (gyro_take_change(&axis_state.gyro) && !axis_state.gyro_saved) {
        axis_state.gyro_saved = true;
        save_learned_bias();
    }

    GyroRecord record = {0};
    record.signature = gyro_ready(&axis_state.gyro) ? GYRO_SIGNATURE : 0;
    record.revision = gyro_adjustments(&axis_state.gyro);
    gyro_offsets(&axis_state.gyro, record.bias, record.accel);
    publish_gyro(&record);

    for (unsigned i = 0; i < 3; ++i)
        inputs->controls.gyro[i] = out_gyro[i];
    for (unsigned i = 0; i < 3; ++i)
        inputs->controls.accel[i] = out_accel[i];
    return gyro_ready(&axis_state.gyro);
}

static inline uint16_t axis_distance(int16_t value)
{
    uint16_t magnitude = value;
    if (value < 0)
        magnitude = -magnitude;
    return magnitude;
}

static inline bool detect_activity(const Controls *out)
{
    if (out->buttons_valid) {
        uint32_t buttons = out->buttons.mask;
        if (!axis_state.buttons_seen || buttons != axis_state.previous_buttons) {
            axis_state.previous_buttons = buttons;
            axis_state.buttons_seen = true;
            return true;
        }
    }
    if (out->axes_valid) {
        if (axis_distance(out->sticks[0]) > 24576 || axis_distance(out->sticks[1]) > 24576 ||
            axis_distance(out->sticks[2]) > 24576 || axis_distance(out->sticks[3]) > 24576)
            return true;
    }
    return false;
}

static inline void update_coverage(uint16_t ms)
{
    if (session.remaining_ms <= ms) {
        cancel_session();
        return;
    }
    session.remaining_ms -= ms;

    uint8_t coverage = session.coverage;
    const StickRun *run = stick_run(&axis_state.sticks);
    for (unsigned i = 0; i < 4; ++i) {
        uint8_t bit = COVERED_LX << i;
        if (coverage & bit)
            continue;
        if (run->high[i] <= run->low[i])
            continue;
        if (run->high[i] - run->low[i] >= MIN_SPAN)
            coverage |= bit;
    }

    if (!(coverage & COVERED_LT) && session.lt_max > session.lt_min &&
        (unsigned)(session.lt_max - session.lt_min) >= MIN_SPAN)
        coverage |= COVERED_LT;
    if (!(coverage & COVERED_RT) && session.rt_max > session.rt_min &&
        (unsigned)(session.rt_max - session.rt_min) >= MIN_SPAN)
        coverage |= COVERED_RT;
    session.coverage = coverage;

    for (unsigned i = 0; i < 4; ++i) {
        if (run->centered[i] && !session.center_logged[i]) {
            trace_log("cvg%u %d", i, stick_limits(&axis_state.sticks)->center[i]);
            session.center_logged[i] = true;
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

    if (session.mode != CAL_IDLE)
        update_coverage(ms);
}
