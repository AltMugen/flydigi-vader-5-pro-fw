#include "command.h"

typedef struct {
    uint8_t command;
    CommandHandler handle;
} Command;

static Command handlers[64];
static uint8_t count;

int handle_legacy(const uint8_t *request, unsigned size, uint8_t *reply, unsigned capacity);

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
    if (request[0] != 0x5a || request[1] != 0xa5)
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
