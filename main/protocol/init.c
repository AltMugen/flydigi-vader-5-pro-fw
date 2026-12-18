#include "command.h"

void register_device_commands(void);
void register_output_commands(void);
void register_calibration_commands(void);
void register_settings_commands(void);
void register_profile_commands(void);
void register_test_commands(void);

void init_commands(void)
{
    register_device_commands();
    register_output_commands();
    register_calibration_commands();
    register_settings_commands();
    register_profile_commands();
    register_test_commands();
}
