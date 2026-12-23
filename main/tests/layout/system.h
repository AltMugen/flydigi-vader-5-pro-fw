#include "display/indication.h"
#include "base/frame.h"
#include "protocol/control_claim.h"
#include "protocol/link_monitor.h"
#include "protocol/radio_commands.h"
#include "protocol/transport.h"
#include "control/boot.h"
#include "system/device.h"
#include "system/settings.h"
#include "system/status.h"
#include "driver/timebase.h"

static inline void layout_system(void)
{
    OFFSET(BootState, reason);
    SIZE(ChannelReport);
    SIZE(DeviceInfo);
    OFFSET(DeviceInfo, main_version);
    OFFSET(DeviceInfo, model);
    OFFSET(DeviceInfo, name);
    OFFSET(DeviceInfo, revision);
    OFFSET(DeviceInfo, serial);
    SIZE(DeviceStatus);
    OFFSET(DeviceStatus, mode);
    OFFSET(DeviceStatus, transport);
    OFFSET(DeviceStatus, link);
    OFFSET(DeviceStatus, stage);
    OFFSET(DeviceStatus, power);
    OFFSET(DeviceStatus, resume);
    OFFSET(DeviceStatus, active);
    OFFSET(DeviceStatus, charging);
    OFFSET(DeviceStatus, cable);
    OFFSET(DeviceStatus, connected);
    OFFSET(DeviceStatus, percent);
    OFFSET(DeviceStatus, battery_step);
    OFFSET(DeviceStatus, battery_level);
    OFFSET(DeviceStatus, flags);
    OFFSET(DeviceStatus, extra);
    OFFSET(Indication, test);
    OFFSET(Indication, transition.duration);
    SIZE(Inputs);
    OFFSET(Inputs, battery.level);
    OFFSET(Inputs, controls.buttons);
    OFFSET(Inputs, controls.buttons_valid);
    OFFSET(Inputs, controls.axes_valid);
    OFFSET(Inputs, controls.accel);
    OFFSET(Inputs, controls.imu_valid);
    OFFSET(Inputs, controls.rt);
    OFFSET(Inputs, output_ready);
    OFFSET(Inputs, controls.gyro);
    OFFSET(Inputs, controls.lt);
    OFFSET(Inputs, controls.mapped);
    OFFSET(Inputs, controls.mapped.lt);
    OFFSET(Inputs, controls.mapped.valid);
    OFFSET(Inputs, controls.sticks);
    OFFSET(Inputs, feedback.left);
    OFFSET(Inputs, feedback.lt);
    OFFSET(Inputs, output);
    OFFSET(Inputs, raw.axes);
    OFFSET(Inputs, raw.gyro);
    OFFSET(Inputs, switches);
    OFFSET(MonitorReport, channels[1]);
    OFFSET(MonitorReport, channels[2]);
    OFFSET(MonitorReport, flags);
    OFFSET(MonitorReport, seconds);
    OFFSET(RadioCommands, version);
    OFFSET(Settings, global.stick_bits);
    OFFSET(Settings, global.trace_flags);
    OFFSET(Settings, slot);
    OFFSET(Timebase, due);
    OFFSET(Timebase, due[TIMEBASE_SECOND]);
    OFFSET(Timebase, elapsed);
    OFFSET(TransportStats, accepted);
}
