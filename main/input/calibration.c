#include "input/calibration.h"
#include "base/side.h"
#include "base/trace.h"
#include "input/axes.h"
#include "input/calibration_session.h"
#include "input/motion.h"
#include <string.h>

/* The records as they were last handed over to be kept. The write to flash
 * may come after the call that hands it over returns and reads the record then, so
 * each has a place here that outlives the call. */
static struct {
    StickRecord sticks;
    GyroRecord gyro;         /* from the end of a session */
    GyroRecord learned_gyro; /* from a bias learned at rest */
} saved;

bool valid_stick_record(const StickRecord *record)
{
    for (unsigned i = 0; i < STICK_AXES; ++i) {
        int32_t center = record->center[i];
        int32_t low = record->minimum[i];
        int32_t high = record->maximum[i];
        int32_t lower_span = center - low;
        int32_t upper_span = high - center;
        if (center < 5000 || center > 25000)
            return false;
        if (center <= low || center >= high)
            return false;
        if (lower_span < 1000 || upper_span < 1000)
            return false;
    }
    return true;
}

void calibration_init(void)
{
    axes_init();
    motion_init();
    calibration_session_init();

    const StickRecord *stick = stick_record();
    if (stick->signature == STICK_SIGNATURE && valid_stick_record(stick))
        axes_load(stick);
    const GyroRecord *gyro = gyro_record();
    if (gyro->signature == GYRO_SIGNATURE)
        motion_load_bias(gyro->bias);
}

void save_stick_calibration(void)
{
    memset(&saved.sticks, 0, sizeof saved.sticks);
    saved.sticks.signature = STICK_SIGNATURE;
    axes_store(&saved.sticks);
    if (saved.sticks.signature != STICK_SIGNATURE || !valid_stick_record(&saved.sticks)) {
        trace_log("cal stick invalid");
        return;
    }
    calibration_save_sticks(&saved.sticks);
}

/* Fills a gyro record with the current bias and the given revision and
 * hands it over to be kept. */
static void write_gyro(GyroRecord *record, uint16_t revision)
{
    memset(record, 0, sizeof *record);
    record->signature = GYRO_SIGNATURE;
    record->revision = revision;
    motion_bias(record->bias);
    calibration_save_gyro(record);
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
