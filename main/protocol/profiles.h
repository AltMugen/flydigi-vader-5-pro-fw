#ifndef MAIN_PROFILE_COMMANDS_H
#define MAIN_PROFILE_COMMANDS_H

#include <stdint.h>

uint8_t profile_checksums(uint8_t selected, uint8_t *out, uint16_t *size);
int profile_read(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply);
int profile_write(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply);

void notify_mapping(void);
void send_mapping_notice(void);

#endif
