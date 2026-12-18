#include "profiles.h"
#include "command.h"
#include "legacy.h"
#include "log.h"
#include "system/settings.h"
#include "storage/current.h"
#include "storage/crc.h"
#include <string.h>

extern const char log_reset_post[], log_slot_save[], log_switch_post[], log_switch_skip[];

static uint8_t pending;

static int profile_reset(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size) {
        build_reply(0xaf, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    if (data[0] >= 0xfe)
        request_reset(data[0]);
    else
        request_config_reset(data[0]);
    trace_log(log_reset_post, data[0]);
    build_reply(0xaf, 0, NULL, 0, reply);
    return REPORT_SIZE;
}

static int profile_save(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 2) {
        build_reply(0xa7, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    request_save(data[0], data[1]);
    trace_log(log_slot_save, data[0], data[1]);
    build_reply(0xa7, 0, NULL, 0, reply);
    return REPORT_SIZE;
}

static uint16_t slot_crc(uint8_t slot)
{
    uint8_t header[4];
    if (mapping_header(slot, header) >= sizeof(header))
        return header[2] | header[3] << 8;
    return 0;
}

uint8_t profile_checksums(uint8_t selected, uint8_t *out, uint16_t *size)
{
    memset(out, 0, 11);
    out[0] = selected;
    for (uint8_t slot = 0; slot < 4; ++slot) {
        uint16_t crc = slot_crc(slot);
        out[1 + 2 * slot] = crc;
        out[2 + 2 * slot] = crc >> 8;
    }

    uint8_t bytes[4 + sizeof(GlobalConfig)];
    memcpy(bytes, "XMUL", 4);
    memcpy(bytes + 4, &settings()->global, sizeof(GlobalConfig));
    uint16_t crc = crc16(bytes, sizeof(bytes));
    out[9] = crc;
    out[10] = crc >> 8;
    *size = 11;
    return 0;
}

static void profile_reply(uint8_t *reply)
{
    uint16_t size = 0;
    uint8_t checksums[11];
    uint8_t slot = settings()->slot;
    uint8_t result = profile_checksums(slot, checksums, &size);
    uint8_t status = 0;
    uint8_t used = 0;
    uint8_t *payload = NULL;
    if (result == 0 && size) {
        payload = checksums;
        used = size;
    } else {
        status = 4;
    }
    build_reply(0xa1, status, payload, used, reply);
}

static int profile_list(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    profile_reply(reply);
    return REPORT_SIZE;
}

static int switch_reply(const char *message, uint8_t slot, const uint8_t *checksums,
                        uint8_t size, uint8_t *reply)
{
    trace_log(message, slot);
    build_reply(0xa2, 0, checksums, size, reply);
    return REPORT_SIZE;
}

static int profile_select(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    uint16_t length = 0;
    uint8_t checksums[11];
    if (!size) {
        build_reply(0xa2, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    if (data[0] >= 4) {
        build_reply(0xa2, 1, NULL, 0, reply);
        return REPORT_SIZE;
    }
    uint8_t current = settings()->slot;
    uint8_t slot = data[0];
    uint8_t result = profile_checksums(slot, checksums, &length);
    if (!result && length) {
        if (slot != current) {
            request_slot(0, slot);
            return switch_reply(log_switch_post, slot, checksums, length, reply);
        }
        return switch_reply(log_switch_skip, slot, checksums, length, reply);
    }
    build_reply(0xa2, 4, NULL, 0, reply);
    return REPORT_SIZE;
}

void register_profile_commands(void)
{
    register_command(0xa1, profile_list);
    register_command(0xa2, profile_select);
    register_command(0xa3, profile_read);
    register_command(0xa4, profile_write);
    register_command(0xa7, profile_save);
    register_command(0xaf, profile_reset);
}

void notify_mapping(void)
{
    pending = 1;
}

void send_mapping_notice(void)
{
    if (!pending)
        return;
    pending = 0;
    uint8_t frame[REPORT_SIZE];
    profile_reply(frame);
    post_frame(0, frame, 1);
}
