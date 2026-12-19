#include "command.h"

void init_commands(void)
{
    register_device_commands();
    register_output_commands();
    register_power_commands();
    register_settings_commands();
    register_profile_commands();
    register_test_commands();
}
