#ifndef MAIN_COMMAND_H
#define MAIN_COMMAND_H

#include <stdint.h>

enum {
    REPORT_SIZE = 32,
    MAX_REQUEST = 27,
    MAX_REPLY = 26
};

static inline uint8_t frame_checksum(const uint8_t *frame)
{
    uint8_t sum = 0;
    for (int i = 2; i < REPORT_SIZE - 1; ++i)
        sum += frame[i];
    return sum;
}

typedef int (*CommandHandler)(uint8_t command, const uint8_t *payload, uint8_t size,
                              uint8_t *reply);

int parse_request(const uint8_t *frame, uint8_t *command, const uint8_t **payload,
                  uint8_t *payload_size);

void register_command(uint8_t command, CommandHandler handler);
void register_device_commands(void);
void register_output_commands(void);
void register_power_commands(void);
void register_settings_commands(void);
void register_profile_commands(void);
void register_test_commands(void);

void init_commands(void);
int dispatch_command(const uint8_t *request, uint8_t *reply);
void build_reply(uint8_t command, uint8_t status, const void *payload, uint8_t size,
                 uint8_t *reply);

#endif
