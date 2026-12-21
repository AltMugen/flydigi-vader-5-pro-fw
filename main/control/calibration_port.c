#include "haptics/notify.h"
#include "input/calibration.h"
#include "display/indication.h"
#include "protocol/signals.h"
#include "system/live_records.h"

/* What input/calibration.h asks the rest of the firmware for. */

static const Pulse calibration_pulse = {
    .type = PULSE_CUSTOM, .left = 64, .right = 64, .on_ms = 300, .off_ms = 0, .repeat = 1};

void calibration_indicate(bool active)
{
    indicate_calibration(active);
}

void calibration_cue(void)
{
    request_pulse(calibration_pulse);
}

void calibration_save_sticks(const StickRecord *record)
{
    update_sticks(record);
}

void calibration_save_gyro(const GyroRecord *record)
{
    update_gyro(record);
}

void calibration_factory_result(FactoryStatus status, uint8_t error, uint8_t covered,
                                uint8_t centered_axes, bool gyro_ok)
{
    signal_factory_result(status, error, covered, centered_axes, gyro_ok);
}
