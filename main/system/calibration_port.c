#include "haptics/notify.h"
#include "input/calibration.h"
#include "display/indication.h"
#include "protocol/signals.h"
#include "system/live_records.h"

/* What input/calibration.h asks the rest of the firmware for. */

void calibration_indicate(bool active)
{
    indicate_calibration(active);
}

void calibration_cue(void)
{
    Pulse pulse = {0, 64, 64, 300, 0, 1};
    request_pulse(pulse);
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
