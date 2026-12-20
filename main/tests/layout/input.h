#include "input/axes.h"
#include "input/axis_smoothing.h"
#include "input/battery.h"
#include "input/calibration.h"
#include "base/frame.h"
#include "input/motion.h"
#include "input/remap.h"
#include "system/settings.h"
#include "system/status.h"

static inline void layout_input(void)
{
    /* The frame of one pass, which the tests fill and read around the
     * functions that take it, as the scheduler does. */
    SIZE(Inputs);
    OFFSET(Inputs, companion);
    OFFSET(Inputs, companion.buttons);
    OFFSET(Inputs, companion.power);
    OFFSET(Inputs, companion.valid);
    OFFSET(Inputs, controls);
    OFFSET(Inputs, controls.axes_valid);
    OFFSET(Inputs, controls.buttons);
    OFFSET(Inputs, controls.buttons.bytes[3]);
    OFFSET(Inputs, controls.buttons_valid);
    OFFSET(Inputs, controls.sticks);
    OFFSET(Inputs, raw.axes);
    OFFSET(Inputs, raw.axes_valid);
    OFFSET(Inputs, raw.gyro);
    OFFSET(Inputs, switches);

    /* State that the caller owns and passes in. The filters' outputs depend
     * on it, and a boundary is reached by setting it rather than by
     * hundreds of samples: the previous battery step for the hysteresis,
     * the filtered value below zero, the stick window and the travel of a
     * run, the gates and ramps of the rebound, the trigger timeouts and the
     * gyro bias. */
    OFFSET(AxisFilter, value);
    OFFSET(BatteryGauge, step);
    SIZE(Rebound);
    OFFSET(Rebound, stick);
    SIZE(ReboundStick);
    OFFSET(ReboundStick, gate.active);
    OFFSET(ReboundStick, radius_sq);
    OFFSET(ReboundStick, release_ms);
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
    OFFSET(GyroCalibration, bias_q8);

    /* The axes and the gyro behind the calibration session. The session
     * test sets their travel and completion directly, since reaching them
     * through samples would test the axes and the gyro again, and reads
     * the centers and bias that a stored record loads. */
    OFFSET(AxisState, sticks.limits.center);
    OFFSET(AxisState, sticks.run.centered);
    OFFSET(AxisState, sticks.run.low);
    OFFSET(MotionState, gyro);
    OFFSET(MotionState, gyro.bias_q8);
    OFFSET(MotionState, gyro.complete);

    /* What shortcuts_init() leaves in the remapping gesture: nothing
     * outside it shows that no gesture is under way. */
    OFFSET(RemapState, gesture.candidate);
    OFFSET(RemapState, gesture.direction);
    OFFSET(RemapState, gesture.source);
    OFFSET(RemapState, gesture.target);
    OFFSET(RemapState, ignored);

    /* The settings that the shortcuts read, from a stub of settings(). */
    OFFSET(Settings, global.local_mapping);
    OFFSET(Settings, global.quick_switch);
    OFFSET(Settings, slot);
}
