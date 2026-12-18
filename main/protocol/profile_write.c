#include "profiles.h"
#include "command.h"
#include "log.h"
#include "system/settings.h"
#include "storage/cache.h"
#include "storage/current.h"
#include "storage/crc.h"
#include <string.h>

extern const char log_full_transfer[], log_delta_transfer[];

enum { IDLE, FULL, DELTA };
enum { BEGIN, WRITE, COMMIT, ABORT, BEGIN_DELTA = 0x10, SPLICE };

/* Full uploads can arrive out of order. In delta mode this buffer starts
 * with the current mapping, then each splice edits it in place. */
static uint8_t buffer[MAPPING_CAPACITY];
static uint8_t mode;
static uint8_t target = 0xff;
static uint16_t used, expected;
static uint32_t expected_crc;

static uint16_t read16(const uint8_t *data)
{
    return data[0] | data[1] << 8;
}

static uint32_t read32(const uint8_t *data)
{
    return (uint32_t)data[0] | (uint32_t)data[1] << 8 |
           (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
}

static void profile_ack(uint8_t op, uint8_t status, uint8_t kind, uint16_t size,
                        uint32_t crc, uint8_t *reply)
{
    memset(reply, 0, REPORT_SIZE);
    reply[0] = 0x5a;
    reply[1] = 0xa5;
    reply[2] = 0xa4;
    reply[3] = op;
    reply[4] = status;
    reply[5] = kind;
    reply[6] = settings()->slot;
    reply[7] = size;
    reply[8] = size >> 8;
    reply[9] = crc;
    reply[10] = crc >> 8;
    reply[11] = crc >> 16;
    reply[12] = crc >> 24;
    reply[31] = frame_checksum(reply);
}

static int valid_transfer(uint8_t kind, unsigned length)
{
    return (kind == CURRENT_LIGHTING || kind == CURRENT_MAPPING) &&
           length && length <= sizeof(buffer);
}

int profile_write(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size == 8 && data[0] == BEGIN) {
        unsigned length = read16(data + 2);
        uint32_t crc = read32(data + 4);
        uint8_t kind = data[1];
        if (!valid_transfer(kind, length)) {
            mode = IDLE;
            profile_ack(BEGIN, 1, kind, 0, 0, reply);
            return REPORT_SIZE;
        }
        mode = FULL;
        target = kind;
        used = 0;
        expected = length;
        expected_crc = crc;
        memset(buffer, 0, length);
        trace_log(log_full_transfer, kind, length);
        profile_ack(BEGIN, 0, kind, length, crc, reply);
        return REPORT_SIZE;
    }

    if (mode == FULL && size >= 4 && data[0] == WRITE) {
        uint16_t offset = read16(data + 1);
        uint8_t available = size - 4;
        uint8_t count = data[3] < available ? data[3] : available;
        if ((unsigned)offset + count > expected || (unsigned)offset + count > sizeof(buffer)) {
            mode = IDLE;
            profile_ack(WRITE, 2, target, used, 0, reply);
            return REPORT_SIZE;
        }
        if (count)
            memcpy(buffer + offset, data + 4, count);
        uint16_t end = offset + count;
        uint16_t previous = used;
        if (end > previous)
            used = end;
        profile_ack(WRITE, 0, target, used, 0, reply);
        return REPORT_SIZE;
    }

    if (size == 16 && data[0] == BEGIN_DELTA) {
        uint8_t kind = data[1];
        uint16_t base_size = read16(data + 2);
        uint32_t base_crc = read32(data + 4);
        uint16_t length = read16(data + 8);
        uint32_t crc = read32(data + 10);
        if (kind != CURRENT_MAPPING || !length || length > sizeof(buffer)) {
            mode = IDLE;
            profile_ack(BEGIN_DELTA, 1, kind, 0, 0, reply);
            return REPORT_SIZE;
        }
        uint16_t n = get_snapshot(kind, buffer, sizeof(buffer));
        uint32_t actual = crc32(buffer, n);
        if (!n || base_size != n || base_crc != actual) {
            mode = IDLE;
            profile_ack(BEGIN_DELTA, 1, kind, n, actual, reply);
            return REPORT_SIZE;
        }
        mode = DELTA;
        target = kind;
        used = base_size;
        expected = length;
        expected_crc = crc;
        trace_log(log_delta_transfer, kind, base_size, length);
        profile_ack(BEGIN_DELTA, 0, kind, base_size, base_crc, reply);
        return REPORT_SIZE;
    }

    if (mode == DELTA && size >= 6 && data[0] == SPLICE) {
        uint16_t offset = read16(data + 1);
        uint16_t remove = read16(data + 3);
        uint8_t insert = data[5];
        if (insert > (uint8_t)(size - 6))
            insert = size - 6;
        uint8_t kind = target;
        if (offset > used || remove > (uint16_t)(used - offset)) {
            mode = IDLE;
            profile_ack(SPLICE, 2, kind, used, 0, reply);
            return REPORT_SIZE;
        }
        uint16_t length = used - remove + insert;
        if (length > sizeof(buffer)) {
            mode = IDLE;
            profile_ack(SPLICE, 2, kind, used, 0, reply);
            return REPORT_SIZE;
        }
        uint16_t from = offset + remove;
        uint16_t to = offset + insert;
        uint16_t tail = used - from;
        memmove(buffer + to, buffer + from, tail);
        if (insert)
            memcpy(buffer + offset, data + 6, insert);
        used = length;
        profile_ack(SPLICE, 0, kind, used, 0, reply);
        reply[13] = offset;
        reply[14] = offset >> 8;
        reply[31] = frame_checksum(reply);
        return REPORT_SIZE;
    }

    if ((mode == FULL || mode == DELTA) && size == 7 && data[0] == COMMIT) {
        uint16_t length = read16(data + 1);
        uint32_t crc = read32(data + 3);
        uint32_t actual = crc32(buffer, used);
        uint8_t kind = target;
        if (length != expected || crc != expected_crc || length != used || crc != actual) {
            mode = IDLE;
            profile_ack(COMMIT, 4, kind, used, actual, reply);
            return REPORT_SIZE;
        }
        if (set_snapshot(kind, buffer, length, 10000)) {
            mode = IDLE;
            profile_ack(COMMIT, 4, kind, used, actual, reply);
            return REPORT_SIZE;
        }
        mode = IDLE;
        profile_ack(COMMIT, 0, kind, length, crc, reply);
        return REPORT_SIZE;
    }

    if (size == 1 && data[0] == ABORT) {
        mode = IDLE;
        profile_ack(ABORT, 0, 0, 0, 0, reply);
        return REPORT_SIZE;
    }
    build_reply(0xa4, 2, NULL, 0, reply);
    return REPORT_SIZE;
}
