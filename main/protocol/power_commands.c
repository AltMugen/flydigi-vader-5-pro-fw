#include "protocol/command.h"
#include "system/reboot.h"
#include "system/service_sequence.h"
#include <stddef.h>

static int power_off(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    build_reply(CMD_POWER_OFF, REPLY_OK, NULL, 0, reply);
    request_power_off();
    return REPORT_SIZE;
}

static int reboot(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    build_reply(CMD_REBOOT, REPLY_OK, NULL, 0, reply);
    request_reboot();
    return REPORT_SIZE;
}

static int service_sequence(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!data || size != 1)
        return reply_status(CMD_SERVICE, REPLY_BAD_LENGTH, reply);
    if (!request_service(data[0]))
        return reply_status(CMD_SERVICE, REPLY_BAD_VALUE, reply);
    return reply_status(CMD_SERVICE, REPLY_OK, reply);
}

void register_power_commands(void)
{
    register_command(CMD_REBOOT, reboot);
    register_command(CMD_POWER_OFF, power_off);
    register_command(CMD_SERVICE, service_sequence);
}
