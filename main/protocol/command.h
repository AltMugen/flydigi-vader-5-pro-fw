#ifndef MAIN_COMMAND_H
#define MAIN_COMMAND_H

#include <stdbool.h>
#include <stdint.h>

/* Every frame between the MCUs and to the host starts with two sync bytes
 * and the command. Most are REPORT_SIZE long and end with a checksum. */
enum { SYNC_FIRST = 0x5a, SYNC_SECOND = 0xa5 };
enum { REPORT_SIZE = 32, MAX_REQUEST = 27, MAX_REPLY = 26 };

static inline bool has_sync(const uint8_t *frame)
{
    return frame[0] == SYNC_FIRST && frame[1] == SYNC_SECOND;
}

static inline void start_frame(uint8_t *frame, uint8_t command)
{
    frame[0] = SYNC_FIRST;
    frame[1] = SYNC_SECOND;
    frame[2] = command;
}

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
