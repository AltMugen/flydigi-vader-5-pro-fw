#include "modes.h"

void set_test_mode(uint8_t enabled)
{
    set_dry_run(enabled);
}

uint8_t test_mode(void)
{
    return dry_run();
}

uint8_t test_command(uint8_t command, const uint8_t *payload, uint8_t size)
{
    output_command(command, payload, size);
    return 0;
}
