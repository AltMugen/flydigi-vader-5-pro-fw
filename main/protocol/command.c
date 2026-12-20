#include "protocol/command.h"
#include "base/util.h"
#include "base/wire.h"
#include "protocol/diagnostic_commands.h"
#include "protocol/handlers.h"
#include <string.h>

typedef struct {
    uint8_t command;
    Handler *handle;
} Command;

/* Every command the host may send outside the diagnostic range, and what
 * answers it. */
static const Command commands[] = {
    {CMD_KEY_EVENTS, key_command},
    {CMD_DEVICE_INFO, get_versions},
    {CMD_SERIAL, get_serial},
    {CMD_PROTOCOL_VERSIONS, get_protocol_versions},
    {CMD_PRODUCT, get_product},
    {CMD_GET_CONTROL, get_control},
    {CMD_DINPUT_REPORTS, set_dinput},
    {CMD_VIBRATION, set_rumble},
    {CMD_SET_CONTROL, set_control},
    {CMD_HAPTIC_MODE, set_motor},
    {CMD_HAPTIC_STREAM, timed_feedback},
    {CMD_REBOOT, reboot},
    {CMD_POWER_OFF, power_off},
    {CMD_SERVICE, service_sequence},
    {CMD_OPTIONS, set_options},
    {PROFILE_LIST, profile_list},
    {PROFILE_SELECT, profile_select},
    {PROFILE_READ, profile_read},
    {PROFILE_WRITE, profile_write},
    {PROFILE_SAVE, profile_save},
    {PROFILE_RESET, profile_reset},
    {CMD_FACTORY, factory_command},
    {CMD_MODEL, change_model},
};

int dispatch_command(const uint8_t *request, uint8_t *reply)
{
    if (!has_sync(request))
        return 0;
    if (request[2] >= 0x30 && request[2] <= 0x3d)
        return handle_legacy(request, REPORT_SIZE, reply, REPORT_SIZE) ? REPORT_SIZE : 0;

    uint8_t command, size;
    const uint8_t *payload;
    if (!parse_request(request, &command, &payload, &size))
        return 0;
    for (unsigned i = 0; i < ARRAY_SIZE(commands); ++i) {
        if (commands[i].command == command)
            return commands[i].handle(command, payload, size, reply);
    }
    return 0;
}

bool parse_request(const uint8_t *frame, uint8_t *command, const uint8_t **payload,
                   uint8_t *payload_size)
{
    if (!has_sync(frame))
        return false;
    if (frame_checksum(frame) != frame[REPORT_SIZE - 1])
        return false;

    /* Wire length includes the command and length fields. */
    uint8_t size = frame[3] - 2;
    if (size > MAX_REQUEST)
        return false;
    *command = frame[2];
    *payload_size = size;
    *payload = frame + 4;
    return true;
}

void build_reply(uint8_t command, uint8_t status, const void *payload, uint8_t size, uint8_t *reply)
{
    memset(reply, 0, REPORT_SIZE);
    start_frame(reply, command);
    if (status == REPLY_OK) {
        reply[3] = 1;
        if (payload && size)
            memcpy(reply + 5, payload, size > MAX_REPLY ? MAX_REPLY : size);
    } else {
        reply[5] = status;
    }
    reply[REPORT_SIZE - 1] = frame_checksum(reply);
}

int reply_status(uint8_t command, ReplyStatus status, uint8_t *reply)
{
    build_reply(command, status, NULL, 0, reply);
    return REPORT_SIZE;
}

int reply_data(uint8_t command, const void *payload, uint8_t size, uint8_t *reply)
{
    build_reply(command, REPLY_OK, payload, size, reply);
    return REPORT_SIZE;
}
