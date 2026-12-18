#ifndef MAIN_COMMAND_H
#define MAIN_COMMAND_H

#include <stdint.h>

enum {
    REPORT_SIZE = 32,
    MAX_REQUEST = 27,
    MAX_REPLY = 26
};

typedef int (*CommandHandler)(uint8_t command, const uint8_t *payload, uint8_t size,
                              uint8_t *reply);

int parse_request(const uint8_t *frame, uint8_t *command, const uint8_t **payload,
                  uint8_t *payload_size);
void init_commands(void);
void register_command(uint8_t command, CommandHandler handler);
int dispatch_command(const uint8_t *request, uint8_t *reply);
void build_reply(uint8_t command, uint8_t status, const void *payload, uint8_t size,
                 uint8_t *reply);

#endif
