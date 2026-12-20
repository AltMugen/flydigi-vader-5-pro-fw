#ifndef MAIN_COMMAND_H
#define MAIN_COMMAND_H

#include "base/wire.h"
#include <stdbool.h>
#include <stdint.h>

/* Requests from the host. The radio chip passes them on and names the ones it
 * reads itself the same way in common/protocol.h. The profile commands are in
 * profiles.c. */
enum {
    CMD_DEVICE_INFO = 0x01,
    CMD_SERIAL = 0x04,
    CMD_PROTOCOL_VERSIONS = 0x07,
    CMD_PRODUCT = 0x0f,
    CMD_GET_CONTROL = 0x10, /* whether a third-party program drives the outputs */
    CMD_DINPUT_REPORTS = 0x11,
    CMD_VIBRATION = 0x12,
    CMD_SET_CONTROL = 0x1c,
    CMD_REBOOT = 0x1d,
    CMD_POWER_OFF = 0x1e,
    CMD_SERVICE = 0x1f, /* update modes, see request_service() */
    CMD_KEY_EVENTS = 0x20,
    CMD_HAPTIC_MODE = 0x53,
    CMD_HAPTIC_STREAM = 0x57,
    CMD_OPTIONS = 0xa0,
    CMD_FACTORY = 0xfa,
    CMD_MODEL = 0xfe
};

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
