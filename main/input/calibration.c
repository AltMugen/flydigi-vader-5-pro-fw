#include "calibration.h"
#include "haptics/pulse.h"
#include <string.h>

void trace_log(const char *format, ...);
void queue_notice(const char *format, ...);
void indicate_calibration(uint8_t active);
void record_event(uint8_t event, const void *data, uint16_t size);
void update_record(uint8_t id, const void *data, uint16_t size, uint16_t source);

extern const char log_right_max[];
extern const char log_right_min[];
extern const char log_left_max[];
extern const char log_left_min[];
extern const char log_right_center[];
extern const char log_left_center[];
extern const char log_cal_exit[];
extern const char notice_cal_end[];
extern const char trace_cal_end[];
extern const char log_invalid_stick[];
extern const char notice_cal_timeout[];
extern const char log_cal_timeout[];
extern const char notice_cal_begin[];
extern const char log_cal_enter[];
extern const char trace_cal_begin[];

Calibration calibration;
volatile uint8_t cal_begin, cal_end, factory_begin, factory_end, cal_cancel;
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

static inline void signal_calibration(void)
{
    Pulse pulse = {0, 64, 64, 300, 0, 1};
    play_pulse(pulse);
}

void calibration_begin(void)
{
    trace_log(trace_cal_begin);
    trigger_guard_init(&calibration.guard);
    stick_begin(&calibration.sticks);
    calibration.lt_min = calibration.rt_min = UINT16_MAX;
    calibration.lt_max = calibration.rt_max = 0;
    calibration.coverage = 0;
    memset(calibration.extrema, 0, 4);
    gyro_offsets(&calibration.gyro, calibration.bias, calibration.accel);
    calibration.active = 1;
    calibration.remaining_ms = 60000;
    indicate_calibration(1);
    signal_calibration();
    record_event(5, NULL, 0);
    trace_log(log_cal_enter);
    queue_notice(notice_cal_begin);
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
    calibration.active = 0;
    calibration.remaining_ms = 0;
    indicate_calibration(0);
    signal_calibration();
    record_event(6, NULL, 0);
    trace_log(log_cal_timeout);
    queue_notice(notice_cal_timeout);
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
    calibration.initialized = 0;
    calibration.rt_min = calibration.lt_min = UINT16_MAX;
    calibration.reported = 0;

    const StickRecord *stick = stick_record();
    if (stick->signature == STICK_SIGNATURE && valid_stick_record(stick)) {
        stick_load(&calibration.sticks, stick->minimum, stick->maximum, stick->center, 15);
        trigger_load(&calibration.sticks, stick->lt_min, stick->lt_max, stick->rt_min, stick->rt_max);
    }
    const GyroRecord *gyro = gyro_record();
    if (gyro->signature == GYRO_SIGNATURE)
        gyro_load(&calibration.gyro, gyro->bias, gyro->accel);
}

void save_stick_calibration(void)
{
    memset(&stick_data, 0, sizeof stick_data);
    stick_data.signature = STICK_SIGNATURE;
    stick_limits(&calibration.sticks, stick_data.minimum, stick_data.maximum, stick_data.center,
                 NULL, NULL);
    trigger_limits(&calibration.sticks, &stick_data.lt_min, &stick_data.lt_max,
                   &stick_data.rt_min, &stick_data.rt_max);
    if (stick_data.signature != STICK_SIGNATURE || !valid_stick_record(&stick_data)) {
        trace_log(log_invalid_stick);
        return;
    }
    update_record(1, &stick_data, sizeof stick_data, 0);
}

void save_gyro_calibration(void)
{
    const GyroRecord *old = gyro_record();
    memset(&gyro_data, 0, sizeof gyro_data);
    gyro_data.signature = GYRO_SIGNATURE;
    if (old->signature == GYRO_SIGNATURE)
        gyro_data.revision = old->revision;
    gyro_offsets(&calibration.gyro, gyro_data.bias, gyro_data.accel);
    update_record(2, &gyro_data, sizeof gyro_data, 0);
}

void calibration_finish(void)
{
    trace_log(trace_cal_end);
    stick_finish(&calibration.sticks);
    if (calibration.lt_min < calibration.lt_max || calibration.rt_min < calibration.rt_max) {
        uint16_t lt_min, lt_max, rt_min, rt_max;
        trigger_limits(&calibration.sticks, &lt_min, &lt_max, &rt_min, &rt_max);
        if (calibration.lt_min < calibration.lt_max) {
            lt_min = calibration.lt_min;
            lt_max = calibration.lt_max;
        }
        if (calibration.rt_min < calibration.rt_max) {
            rt_min = calibration.rt_min;
            rt_max = calibration.rt_max;
        }
        trigger_load(&calibration.sticks, lt_min, lt_max, rt_min, rt_max);
    }
    save_stick_calibration();
    save_gyro_calibration();
    calibration.active = 0;
    calibration.remaining_ms = 0;
    indicate_calibration(0);
    signal_calibration();
    record_event(6, NULL, 0);
    queue_notice(notice_cal_end);

    int32_t center[4], low[4], high[4];
    stick_limits(&calibration.sticks, low, high, center, NULL, NULL);
    trace_log(log_cal_exit);
    trace_log(log_left_center, center[0], center[1]);
    trace_log(log_right_center, center[2], center[3]);
    trace_log(log_left_min, low[0], low[1]);
    trace_log(log_left_max, high[0], high[1]);
    trace_log(log_right_min, low[2], low[3]);
    trace_log(log_right_max, high[2], high[3]);
}
