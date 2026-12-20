#include "command.h"
#include "system/power.h"
#include <stddef.h>

static int power_off(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    build_reply(CMD_POWER_OFF, 0, NULL, 0, reply);
    request_power_off();
    return REPORT_SIZE;
}

static int reboot(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    build_reply(CMD_REBOOT, 0, NULL, 0, reply);
    request_reboot();
    return REPORT_SIZE;
}

static int service_sequence(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!data || size != 1) {
        build_reply(CMD_SERVICE, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    if (!request_service(data[0])) {
        build_reply(CMD_SERVICE, 1, NULL, 0, reply);
        return REPORT_SIZE;
    }
    build_reply(CMD_SERVICE, 0, NULL, 0, reply);
    return REPORT_SIZE;
}

void register_power_commands(void)
{
    register_command(CMD_REBOOT, reboot);
    register_command(CMD_POWER_OFF, power_off);
    register_command(CMD_SERVICE, service_sequence);
}
