#include "display/board_pairing.h"
#include "driver/monitor.h"
#include "input/inputs.h"
#include "protocol/control_claim.h"
#include "protocol/radio_commands.h"
#include "protocol/transport.h"
#include "system/boot.h"
#include "system/device.h"
#include "system/settings.h"
#include "system/shortcut_actions.h"
#include "system/status.h"
#include "driver/timebase.h"
#include "usb/control.h"

static inline void layout_system(void)
{
    OFFSET(BoardPairing, allowed);
    OFFSET(BoardPairing, requested);
    OFFSET(BoardPairing, seen);
    OFFSET(BoardPairing, waiting);
    OFFSET(BootState, reason);
    SIZE(ChannelReport);
    OFFSET(ControlClaim, owner);
    OFFSET(ControlClaim, timeout);
    SIZE(DeviceInfo);
    OFFSET(DeviceInfo, main_version);
    OFFSET(DeviceInfo, name);
    OFFSET(DeviceInfo, radio_version);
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
    SIZE(Inputs);
    OFFSET(Inputs, axes);
    OFFSET(Inputs, battery_level);
    OFFSET(Inputs, controls.buttons);
    OFFSET(Inputs, controls.gyro);
    OFFSET(Inputs, controls.keyboard);
    OFFSET(Inputs, controls.keyboard.consumer_keys);
    OFFSET(Inputs, controls.keyboard.modifiers);
    OFFSET(Inputs, controls.keyboard.mouse_buttons);
    OFFSET(Inputs, controls.keyboard.system_keys);
    OFFSET(Inputs, controls.keyboard.wheel);
    OFFSET(Inputs, controls.left);
    OFFSET(Inputs, controls.lt);
    OFFSET(Inputs, controls.mapped);
    OFFSET(Inputs, controls.mapped.buttons);
    OFFSET(Inputs, controls.mapped.left);
    OFFSET(Inputs, controls.mapped.lt);
    OFFSET(Inputs, controls.mapped.sticks);
    OFFSET(Inputs, controls.mapped.valid);
    OFFSET(Inputs, controls.sticks);
    OFFSET(Inputs, feedback_left);
    OFFSET(Inputs, gyro);
    OFFSET(Inputs, left_analog);
    OFFSET(Inputs, output);
    OFFSET(Inputs, switches);
    OFFSET(MonitorReport, channels[1]);
    OFFSET(MonitorReport, channels[2]);
    OFFSET(MonitorReport, flags);
    OFFSET(MonitorReport, seconds);
    OFFSET(RadioCommands, version);
    OFFSET(Settings, global.stick_bits);
    OFFSET(Settings, global.trace_flags);
    OFFSET(Settings, global.xinput_home);
    OFFSET(Settings, slot);
    OFFSET(ShortcutActions, reset_delay_ms);
    OFFSET(ShortcutActions, reset_pending);
    SIZE(Timebase);
    OFFSET(Timebase, ms5);
    OFFSET(Timebase, second);
    OFFSET(TransportStats, accepted);
    OFFSET(UsbDevice, features);
    OFFSET(UsbDevice, index.low);
    OFFSET(UsbDevice, length);
    OFFSET(UsbDevice, request_type);
    OFFSET(UsbDevice, state);
    OFFSET(UsbDevice, transfer);
    OFFSET(UsbDevice, transfer.offset);
    OFFSET(UsbDevice, transfer.remaining);
    OFFSET(UsbDevice, value.high);
    OFFSET(UsbDevice, value.low);
    OFFSET(UsbTransfer, offset);
}
