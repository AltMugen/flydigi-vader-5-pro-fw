#include "input/calibration.h"
#include "base/trace.h"
#include <string.h>

/* A session that is not ended by then is cancelled. */
enum { CAL_TIMEOUT_MS = 60000 };

static StickRecord stick_data;
static GyroRecord gyro_data;

int valid_stick_record(const StickRecord *record)
{
    for (unsigned i = 0; i < 4; ++i) {
        int32_t center = record->center[i];
        int32_t low = record->minimum[i];
        int32_t high = record->maximum[i];
        int32_t lower_span = center - low;
        int32_t upper_span = high - center;
        if (center < 5000 || center > 25000)
            return 0;
        if (center <= low || center >= high)
            return 0;
        if (lower_span < 1000 || upper_span < 1000)
            return 0;
    }
    return 1;
}

void calibration_begin(void)
{
    trace_log("mbx A CalBeg");
    trigger_guard_init(&calibration.guard);
    stick_begin(&calibration.sticks);
    calibration.lt_min = calibration.rt_min = UINT16_MAX;
    calibration.lt_max = calibration.rt_max = 0;
    calibration.coverage = 0;
    memset(calibration.center_logged, 0, sizeof calibration.center_logged);
    gyro_offsets(&calibration.gyro, calibration.bias, calibration.accel);
    calibration.active = 1;
    calibration.remaining_ms = CAL_TIMEOUT_MS;
    calibration_indicate(1);
    calibration_cue();
    trace_log("cal enter");
    queue_notice("CAL_BEGIN");
}

void calibration_end_session(void)
{
    calibration.active = 0;
    calibration.remaining_ms = 0;
    calibration_indicate(0);
    calibration_cue();
}

void calibration_cancel(void)
{
    stick_cancel(&calibration.sticks);
    if (calibration.factory) {
        gyro_end(&calibration.gyro);
        if (calibration.had_bias)
            gyro_load(&calibration.gyro, calibration.saved_bias, calibration.saved_accel);
        else
            gyro_reset(&calibration.gyro);
        calibration.factory = 0;
    } else {
        gyro_load(&calibration.gyro, calibration.bias, calibration.accel);
    }
    calibration_end_session();
    trace_log("cal timeout");
    queue_notice("CAL_TIMEOUT");
}

void request_calibration(void)
{
    cal_begin = 1;
}

void request_calibration_end(void)
{
    cal_end = 1;
}

void request_factory_calibration(void)
{
    factory_begin = 1;
}

void request_factory_end(void)
{
    factory_end = 1;
}

void request_calibration_cancel(void)
{
    cal_cancel = 1;
}

void calibration_init(void)
{
    stick_init(&calibration.sticks);
    trigger_guard_init(&calibration.guard);
    trigger_stops_init(&calibration.stops);
    gyro_reset(&calibration.gyro);
    calibration.gyro_saved = 0;
    calibration.rt_min = calibration.lt_min = UINT16_MAX;
    calibration.buttons_seen = 0;

    const StickRecord *stick = stick_record();
    if (stick->signature == STICK_SIGNATURE && valid_stick_record(stick)) {
        stick_load(&calibration.sticks, stick->minimum, stick->maximum, stick->center, 15);
        trigger_load(&calibration.sticks, (TriggerRange){stick->lt_min, stick->lt_max},
                     (TriggerRange){stick->rt_min, stick->rt_max});
    }
    const GyroRecord *gyro = gyro_record();
    if (gyro->signature == GYRO_SIGNATURE)
        gyro_load(&calibration.gyro, gyro->bias, gyro->accel);
}

void save_stick_calibration(void)
{
    memset(&stick_data, 0, sizeof stick_data);
    stick_data.signature = STICK_SIGNATURE;
    const AxisLimits *limits = stick_limits(&calibration.sticks);
    memcpy(stick_data.minimum, limits->minimum, sizeof stick_data.minimum);
    memcpy(stick_data.maximum, limits->maximum, sizeof stick_data.maximum);
    memcpy(stick_data.center, limits->center, sizeof stick_data.center);
    const TriggerRange *trigger = trigger_ranges(&calibration.sticks);
    stick_data.lt_min = trigger[LEFT].minimum;
    stick_data.lt_max = trigger[LEFT].maximum;
    stick_data.rt_min = trigger[RIGHT].minimum;
    stick_data.rt_max = trigger[RIGHT].maximum;
    if (stick_data.signature != STICK_SIGNATURE || !valid_stick_record(&stick_data)) {
        trace_log("cal stick invalid");
        return;
    }
    calibration_save(CALIBRATION_STICKS, &stick_data, sizeof stick_data);
}

void calibration_write_gyro(GyroRecord *record, uint16_t revision)
{
    memset(record, 0, sizeof *record);
    record->signature = GYRO_SIGNATURE;
    record->revision = revision;
    gyro_offsets(&calibration.gyro, record->bias, record->accel);
    calibration_save(CALIBRATION_GYRO, record, sizeof *record);
}

/* A session keeps the revision: only a bias learned at rest counts as one. */
void save_gyro_calibration(void)
{
    const GyroRecord *old = gyro_record();
    calibration_write_gyro(&gyro_data, old->signature == GYRO_SIGNATURE ? old->revision : 0);
}

void calibration_finish(void)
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
    calibration_end_session();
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
