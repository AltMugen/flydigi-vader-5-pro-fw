#include "command.h"
#include "protocol/diagnostic_commands.h"
#include <string.h>

typedef struct {
    uint8_t command;
    CommandHandler handle;
} Command;

static Command handlers[64];
static uint8_t count;

void register_command(uint8_t command, CommandHandler handler)
{
    if (!handler || count >= 64)
        return;
    handlers[count].command = command;
    handlers[count].handle = handler;
    ++count;
}

int dispatch_command(const uint8_t *request, uint8_t *reply)
{
    if (!has_sync(request))
        return 0;
    if (request[2] >= 0x30 && request[2] <= 0x3d)
        return handle_legacy(request, REPORT_SIZE, reply, REPORT_SIZE) ? REPORT_SIZE : 0;

    uint8_t command, size;
    const uint8_t *payload;
    if (parse_request(request, &command, &payload, &size) != 0)
        return 0;
    for (unsigned i = 0; i < count; ++i) {
        if (handlers[i].command == command)
            return handlers[i].handle(command, payload, size, reply);
    }
    return 0;
}

int parse_request(const uint8_t *frame, uint8_t *command, const uint8_t **payload,
                  uint8_t *payload_size)
{
    if (!has_sync(frame))
        return -1;
    if (frame_checksum(frame) != frame[REPORT_SIZE - 1])
        return -1;

    /* Wire length includes the command and length fields. */
    uint8_t size = frame[3] - 2;
    if (size > MAX_REQUEST)
        return -1;
    *command = frame[2];
    *payload_size = size;
    *payload = frame + 4;
    return 0;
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

void init_commands(void)
{
    register_device_commands();
    register_output_commands();
    register_power_commands();
    register_settings_commands();
    register_profile_commands();
    register_test_commands();
}
