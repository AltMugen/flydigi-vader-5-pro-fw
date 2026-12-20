#include "haptics/pulse.h"
#include "input/calibration.h"
#include "display/indication.h"
#include "protocol/signals.h"
#include "system/live_records.h"

/* What input/calibration.h asks the rest of the firmware for. */

void calibration_indicate(uint8_t active)
{
    indicate_calibration(active);
}

void calibration_cue(void)
{
    Pulse pulse = {0, 64, 64, 300, 0, 1};
    play_pulse(pulse);
}

void calibration_save(uint8_t record, const void *data, uint16_t size)
{
    update_record(record, data, size, 0);
}

void calibration_factory_result(uint8_t status, uint8_t error, uint8_t covered,
                                uint8_t centered_axes, uint8_t gyro_ok)
{
    signal_factory_result(status, error, covered, centered_axes, gyro_ok);
}
