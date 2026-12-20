#include "input/calibration.h"
#include "base/trace.h"
#include <string.h>

/* The records as they were last handed over to be kept. The write to flash
 * may come after calibration_save() returns and reads the record then, so
 * each has a place here that outlives the call. */
static struct {
    StickRecord sticks;
    GyroRecord gyro;         /* from the end of a session */
    GyroRecord learned_gyro; /* from a bias learned at rest */
} saved;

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
    memset(&saved.sticks, 0, sizeof saved.sticks);
    saved.sticks.signature = STICK_SIGNATURE;
    const AxisLimits *limits = stick_limits(&calibration.sticks);
    memcpy(saved.sticks.minimum, limits->minimum, sizeof saved.sticks.minimum);
    memcpy(saved.sticks.maximum, limits->maximum, sizeof saved.sticks.maximum);
    memcpy(saved.sticks.center, limits->center, sizeof saved.sticks.center);
    const TriggerRange *trigger = trigger_ranges(&calibration.sticks);
    saved.sticks.lt_min = trigger[LEFT].minimum;
    saved.sticks.lt_max = trigger[LEFT].maximum;
    saved.sticks.rt_min = trigger[RIGHT].minimum;
    saved.sticks.rt_max = trigger[RIGHT].maximum;
    if (saved.sticks.signature != STICK_SIGNATURE || !valid_stick_record(&saved.sticks)) {
        trace_log("cal stick invalid");
        return;
    }
    calibration_save(CALIBRATION_STICKS, &saved.sticks, sizeof saved.sticks);
}

/* Fills a gyro record with the current bias and the given revision and
 * hands it over to be kept. */
static void write_gyro(GyroRecord *record, uint16_t revision)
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
    write_gyro(&saved.gyro, old->signature == GYRO_SIGNATURE ? old->revision : 0);
}

/* A bias learned at rest raises the record's revision, up to its limit. */
void save_learned_bias(void)
{
    const GyroRecord *old = gyro_record();
    uint16_t revision = 1;
    if (old->signature == GYRO_SIGNATURE) {
        revision = old->revision;
        if (revision != UINT16_MAX)
            ++revision;
    }
    write_gyro(&saved.learned_gyro, revision);
}
