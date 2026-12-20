#include "input/inputs.h"
#include "storage/changes.h"
#include "system/settings.h"
#include "system/status.h"

static inline void layout_storage(void)
{
    SIZE(Change);
    OFFSET(Change, operation);
    OFFSET(Change, source);
    OFFSET(SettingsManager, pending);
    OFFSET(SettingsManager, read);
    OFFSET(GlobalConfig, stick_bits);
    OFFSET(Inputs, controls.buttons.bytes[3]);
    OFFSET(Inputs, controls.gyro);
    OFFSET(Inputs, controls.imu_valid);
    SIZE(LinkState);
    OFFSET(LinkState, battery_step);
    OFFSET(Settings, global);
    OFFSET(Settings, global.pairing);
    OFFSET(Settings, global.stick_bits);
    OFFSET(Settings, global.suppress_trace);
    OFFSET(Settings, global.third_party);
    OFFSET(Settings, slot);
}
