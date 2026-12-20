#include "input/calibration_session.h"
#include "input/axes.h"
#include "input/calibration.h"
#include "input/motion.h"
#include "base/trace.h"
#include "base/ram_code.h"
#include <string.h>

/* The raw travel an axis or a trigger has to show before it counts as
 * covered. */
enum { MIN_SPAN = 10000 };

/* A session that is not ended by then is cancelled. */
enum { CAL_TIMEOUT_MS = 60000 };

/* Whether a session runs and who started it. While one runs the sticks and
 * triggers are measured and not shaped. */
typedef enum {
    CAL_IDLE,
    CAL_USER,   /* started by the shortcut or the host, ends by request or by timeout */
    CAL_FACTORY /* started by the factory test, also calibrates the gyro and reports */
} CalibrationMode;

/* What the request functions ask the next pass for, in the order
 * calibration_handle_requests() looks at them. */
typedef enum {
    CAL_REQUEST_CANCEL,
    CAL_REQUEST_FACTORY_BEGIN,
    CAL_REQUEST_FACTORY_END,
    CAL_REQUEST_TOGGLE, /* begin a user's session, or accept the one that runs */
    CAL_REQUEST_END,
    CAL_REQUEST_COUNT
} CalibrationRequest;

/* One calibration session and the requests that start and end it. */
static struct {
    CalibrationMode mode;
    uint32_t remaining_ms; /* until a session nobody ends is cancelled */
    /* The lowest and highest raw reading of each trigger in this session. */
    uint16_t lt_min, lt_max, rt_min, rt_max;
    uint8_t coverage;      /* Coverage bits */
    bool center_logged[4]; /* the trace has shown this axis's new center */
    /* The gyro bias from before the session, for a session that is
     * cancelled. accel is always zero: motion_bias() fills it so. */
    int16_t bias[3], accel[3];
    /* The same for a factory run, which starts the gyro from no bias, and
     * whether there was a bias at all. */
    int16_t saved_bias[3], saved_accel[3];
    bool had_bias;
    /* Set by the request functions and taken by the next pass. Both run in
     * the main loop: the commands, the factory test and the shortcuts ask,
     * and the scheduler takes them. */
    bool requested[CAL_REQUEST_COUNT];
} session;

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
    axes_begin_run();
    session.lt_min = session.rt_min = UINT16_MAX;
    session.lt_max = session.rt_max = 0;
    session.coverage = 0;
    memset(session.center_logged, 0, sizeof session.center_logged);
    motion_bias(session.bias, session.accel);
    session.mode = CAL_USER;
    session.remaining_ms = CAL_TIMEOUT_MS;
    calibration_indicate(true);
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
    calibration_indicate(false);
    calibration_cue();
}

/* Puts back the bias from before a factory run, or none if there was none. */
static void restore_factory_bias(void)
{
    if (session.had_bias)
        motion_load_bias(session.saved_bias, session.saved_accel);
    else
        motion_forget_bias();
}

static void cancel_session(void)
{
    axes_cancel_run();
    if (session.mode == CAL_FACTORY) {
        motion_end_run();
        restore_factory_bias();
    } else {
        motion_load_bias(session.bias, session.accel);
    }
    end_session();
    trace_log("cal timeout");
    queue_notice("CAL_TIMEOUT");
}

static void finish_session(void)
{
    trace_log("mbx A CalEnd");
    /* A trigger that has not moved keeps its range. */
    TriggerRange left = axes_trigger_ranges()[LEFT], right = axes_trigger_ranges()[RIGHT];
    if (session.lt_min < session.lt_max)
        left = (TriggerRange){session.lt_min, session.lt_max};
    if (session.rt_min < session.rt_max)
        right = (TriggerRange){session.rt_min, session.rt_max};
    axes_finish_run(left, right);
    save_stick_calibration();
    save_gyro_calibration();
    end_session();
    queue_notice("CAL_END");

    const AxisLimits *limits = axes_limits();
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
    session.had_bias = motion_bias(session.saved_bias, session.saved_accel);
    begin_session();
    session.mode = CAL_FACTORY;
    motion_begin_run();
    queue_notice("FACT_CAL_BEGIN");
}

static inline void accept_factory(void)
{
    axes_finish_run((TriggerRange){session.lt_min, session.lt_max},
                    (TriggerRange){session.rt_min, session.rt_max});
    StickRecord record = {.signature = STICK_SIGNATURE};
    axes_store(&record);
    calibration_save_sticks(&record);
}

static inline void end_factory(void)
{
    if (session.mode != CAL_FACTORY) {
        calibration_factory_result(FACTORY_STATUS_NOT_RUNNING, FACTORY_ERROR_NONE, 0, 0, false);
        return;
    }

    const StickRun *run = axes_run();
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

    bool gyro_ok = motion_end_run();
    uint8_t error = FACTORY_ERROR_NONE;
    if (complete && gyro_ok) {
        accept_factory();
    } else {
        axes_cancel_run();
        restore_factory_bias();
        if (!complete)
            error |= FACTORY_ERROR_TRAVEL;
        if (!gyro_ok)
            error |= FACTORY_ERROR_GYRO;
    }

    end_session();
    queue_notice("FACT_CAL_END %u", error);
    calibration_factory_result(FACTORY_STATUS_OK, error, session.coverage, mask, gyro_ok);
}

RAM_CODE void calibration_handle_requests(void)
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

/* Widens the triggers' ranges by this sample. */
static inline void measure_triggers(const RawAxes *raw)
{
    if (session.lt_min > raw->lt)
        session.lt_min = raw->lt;
    if (session.lt_max < raw->lt)
        session.lt_max = raw->lt;
    if (session.rt_min > raw->rt)
        session.rt_min = raw->rt;
    if (session.rt_max < raw->rt)
        session.rt_max = raw->rt;
}

static inline void update_coverage(uint16_t ms)
{
    if (session.remaining_ms <= ms) {
        cancel_session();
        return;
    }
    session.remaining_ms -= ms;

    uint8_t coverage = session.coverage;
    const StickRun *run = axes_run();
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
            trace_log("cvg%u %d", i, axes_limits()->center[i]);
            session.center_logged[i] = true;
        }
    }
}

RAM_CODE void calibration_track(uint16_t ms, const RawAxes *raw)
{
    if (session.mode == CAL_IDLE)
        return;
    if (raw)
        measure_triggers(raw);
    update_coverage(ms ? ms : 1);
}
