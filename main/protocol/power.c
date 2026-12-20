#include "command.h"
#include "system/power.h"
#include <stddef.h>

static int power_off(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    build_reply(0x1e, 0, NULL, 0, reply);
    request_power_off();
    return REPORT_SIZE;
}

static int reboot(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    build_reply(0x1d, 0, NULL, 0, reply);
    request_reboot();
    return REPORT_SIZE;
}

static int service_sequence(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!data || size != 1) {
        build_reply(0x1f, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    if (!request_service(data[0])) {
        build_reply(0x1f, 1, NULL, 0, reply);
        return REPORT_SIZE;
    }
    build_reply(0x1f, 0, NULL, 0, reply);
    return REPORT_SIZE;
}

void register_power_commands(void)
{
    register_command(0x1d, reboot);
    register_command(0x1e, power_off);
    register_command(0x1f, service_sequence);
}
