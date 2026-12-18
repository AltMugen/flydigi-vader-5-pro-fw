#include "profiles.h"
#include "command.h"
#include "system/settings.h"
#include "storage/cache.h"
#include "storage/current.h"
#include "storage/crc.h"
#include <string.h>

enum { PAGE_SIZE = REPORT_SIZE - 12 };

static uint8_t snapshot[MAPPING_CAPACITY];
static uint8_t valid;
static uint8_t cached_kind = 0xff;
static uint16_t cached_size;

static void send_page(uint8_t *reply, uint8_t error, uint8_t kind, uint8_t slot,
                      uint16_t total, uint8_t index, const uint8_t *data, uint8_t count)
{
    memset(reply, 0, REPORT_SIZE);
    reply[0] = 0x5a;
    reply[1] = 0xa5;
    reply[2] = 0xa3;
    reply[3] = 0;
    reply[4] = error;
    reply[5] = kind;
    reply[6] = slot;
    reply[7] = total;
    reply[8] = total >> 8;
    reply[9] = index;
    reply[10] = count;
    if (data && count)
        memcpy(reply + 11, data, count);
    reply[31] = frame_checksum(reply);
}

static void send_digest(uint8_t *reply, uint8_t error, uint8_t kind, uint8_t slot,
                        uint16_t total, uint32_t crc)
{
    memset(reply, 0, REPORT_SIZE);
    reply[0] = 0x5a;
    reply[1] = 0xa5;
    reply[2] = 0xa3;
    reply[3] = 1;
    reply[4] = error;
    reply[5] = kind;
    reply[6] = slot;
    reply[7] = total;
    reply[8] = total >> 8;
    reply[9] = crc;
    reply[10] = crc >> 8;
    reply[11] = crc >> 16;
    reply[12] = crc >> 24;
    reply[31] = frame_checksum(reply);
}

static uint16_t refresh(uint8_t kind)
{
    uint16_t size = get_snapshot(kind, snapshot, sizeof(snapshot));
    if (!size) {
        valid = 0;
        cached_size = 0;
        return 0;
    }
    valid = 1;
    cached_kind = kind;
    cached_size = size;
    return size;
}

static void read_digest(const uint8_t *data, uint8_t *reply)
{
    uint8_t kind = data[1];
    uint16_t total = refresh(kind);
    if (!total) {
        send_digest(reply, 4, kind, settings()->slot, 0, 0);
        return;
    }
    uint32_t crc = crc32(snapshot, total);
    send_digest(reply, 0, kind, settings()->slot, total, crc);
}

/* Page zero starts a new snapshot. Later pages read the same copy. */
static int ensure_snapshot(uint8_t kind, uint8_t index)
{
    if (!index || !valid || cached_kind != kind)
        return refresh(kind) != 0;
    else
        return 1;
}

int profile_read(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size >= 4 && data[0] == 0) {
        uint8_t kind = data[1];
        uint8_t index = data[2];
        uint8_t count = data[3];
        if (count == 0 || count > PAGE_SIZE)
            count = PAGE_SIZE;

        if (!ensure_snapshot(kind, index)) {
            send_page(reply, 4, kind, settings()->slot, 0, index, NULL, 0);
            return REPORT_SIZE;
        }
        uint16_t total = cached_size;
        uint16_t offset = index * count;
        if (offset >= total) {
            send_page(reply, 2, kind, settings()->slot, total, index, NULL, 0);
            return REPORT_SIZE;
        }
        uint16_t remaining = total - offset;
        if (count > remaining)
            count = remaining;
        send_page(reply, 0, kind, settings()->slot, total, index, snapshot + offset, count);
        return REPORT_SIZE;
    }
    if (size == 2 && data[0] == 1) {
        read_digest(data, reply);
        return REPORT_SIZE;
    }
    build_reply(0xa3, 2, NULL, 0, reply);
    return REPORT_SIZE;
}
