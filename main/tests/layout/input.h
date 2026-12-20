#include "input/axis_smoothing.h"
#include "input/battery.h"
#include "input/calibration.h"
#include "input/inputs.h"
#include "input/remap.h"
#include "system/settings.h"
#include "system/status.h"

static inline void layout_input(void)
{
    OFFSET(AxisFilter, value);
    OFFSET(BatteryGauge, step);
    OFFSET(Calibration, coverage);
    OFFSET(Calibration, gyro);
    OFFSET(Calibration, gyro.bias_q8);
    OFFSET(Calibration, gyro.complete);
    OFFSET(Calibration, lt_min);
    OFFSET(Calibration, remaining_ms);
    OFFSET(Calibration, sticks.limits.center);
    OFFSET(Calibration, sticks.run.centered);
    OFFSET(Calibration, sticks.run.low);
    OFFSET(GyroCalibration, bias_q8);
    SIZE(Inputs);
    OFFSET(Inputs, axes);
    OFFSET(Inputs, changed);
    OFFSET(Inputs, companion.buttons);
    OFFSET(Inputs, companion.power);
    OFFSET(Inputs, companion.valid);
    OFFSET(Inputs, controls.axes_valid);
    OFFSET(Inputs, controls.buttons);
    OFFSET(Inputs, controls.buttons.bytes[3]);
    OFFSET(Inputs, controls.buttons_valid);
    OFFSET(Inputs, controls.sticks);
    OFFSET(Inputs, gyro);
    OFFSET(Inputs, switches);
    SIZE(Rebound);
    OFFSET(Rebound, stick);
    SIZE(ReboundStick);
    OFFSET(ReboundStick, gate.active);
    OFFSET(ReboundStick, radius_sq);
    OFFSET(ReboundStick, release_ms);
    OFFSET(RemapState, gesture.candidate);
    OFFSET(RemapState, gesture.direction);
    OFFSET(RemapState, gesture.source);
    OFFSET(RemapState, gesture.target);
    OFFSET(RemapState, ignored);
    OFFSET(Settings, global.local_mapping);
    OFFSET(Settings, global.quick_switch);
    OFFSET(Settings, slot);
    OFFSET(StickCalibration, run.active);
    OFFSET(StickCalibration, limits.center);
    OFFSET(StickCalibration, run.centered);
    OFFSET(StickCalibration, run.high);
    OFFSET(StickCalibration, run.low);
    OFFSET(StickCalibration, limits.maximum);
    OFFSET(StickCalibration, limits.minimum);
    OFFSET(StickCalibration, run.saved);
    OFFSET(StickCalibration, tracker.window);
    OFFSET(TriggerGuard, held);
    OFFSET(TriggerGuard, timeout);
}
