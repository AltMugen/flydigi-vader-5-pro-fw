#include "system/device.h"
#include "system/live_records.h"
#include "system/settings.h"
#include "system/status.h"
#include "lighting/record.h"
#include "lighting/presets.h"
#include "lighting/live.h"
#include "base/bytes.h"
#include "base/trace.h"
#include "haptics/profile.h"
#include "haptics/required.h"
#include "input/calibration.h"
#include "protocol/command.h"
#include "protocol/diagnostic_commands.h"
#include "protocol/transfer.h"
#include "profile/cache.h"
#include "profile/current.h"
#include "profile/defaults.h"
#include "storage/records.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* What the host can read back: whole live structures, single records as
 * they are in use, and single records as flash holds them. */

/* Copies a record out whole. Returns its size, or 0 when there is no record
 * or it does not fit. */
static uint16_t copy_out(uint8_t *out, uint16_t capacity, const void *record, uint16_t size)
{
    if (!record || !size || size > capacity)
        return 0;
    memcpy(out, record, size);
    return size;
}

/* The link record as a host reads it. */
static uint16_t read_link(uint8_t *out, uint16_t capacity)
{
    const DeviceStatus *s = device_status();
    const uint8_t record[] = {s->mode,         s->transport, s->link,  s->active,
                              s->resume,       s->charging,  s->cable, s->percent,
                              s->battery_step, s->flags,     s->extra};
    return copy_out(out, capacity, record, sizeof record);
}

/* GPA6 RAM IDs select complete snapshots. Flash keys identify individual
 * records and include a slot number for mapping, lighting and motors. */
static uint16_t read_current(CurrentRecord kind, uint8_t *out, uint16_t capacity)
{
    if (!out || !capacity)
        return 0;

    switch (kind) {
        case CURRENT_LINK:
            return read_link(out, capacity);
        case CURRENT_SETTINGS:
            return copy_out(out, capacity, settings(), sizeof(Settings));
        case CURRENT_DEVICE:
            return copy_out(out, capacity, device_info(), sizeof(DeviceInfo));
        case CURRENT_STICKS:
            return copy_out(out, capacity, stick_record(), sizeof(StickRecord));
        case CURRENT_LIGHTING:
            return copy_out(out, capacity, lighting_data(), lighting_size());
        case CURRENT_MAPPING:
            return copy_out(out, capacity, cache_data(), cache_size());
        case CURRENT_HAPTICS:
            /* The stored profile, then the one a program has overridden it with. */
            if (capacity < 2 * sizeof(HapticProfile))
                break;
            memcpy(out, haptic_profile(), sizeof(HapticProfile));
            memcpy(out + sizeof(HapticProfile), haptic_overrides(), sizeof(HapticProfile));
            return 2 * sizeof(HapticProfile);
        case CURRENT_GYRO:
            return copy_out(out, capacity, published_gyro(), sizeof(GyroRecord));
    }
    return 0;
}

static uint16_t read_default(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint16_t size = 0;
    const void *record;
    if (!out || !capacity)
        return 0;
    switch (key) {
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            record = default_mapping(&size);
            break;
        case KEY_LIGHTING ... KEY_SLOT - 1:
            record = default_lighting(device_info()->model, &size);
            break;
        case KEY_AUDIO ... KEY_MODE - 1:
            record = default_audio(&size);
            break;
        case KEY_GLOBAL:
            record = default_global(&size);
            break;
        default:
            return 0;
    }
    return copy_out(out, capacity, record, size);
}

enum { DIAGNOSTIC_DONE = 0 };

/* The reply to a read: the transfer's id, then how many chunks and how many
 * bytes will follow, both little-endian. */
enum { TRANSFER_REPLY_SIZE = 5 };

static uint8_t dispatch_blob(uint16_t size, uint8_t key, uint8_t *out, uint8_t capacity,
                             uint8_t *written, uint8_t source)
{
    uint8_t id = 0;
    uint16_t chunks = 0;
    if (capacity < TRANSFER_REPLY_SIZE || !size || transfer_start(size, &id, &chunks))
        return DIAGNOSTIC_NOT_READY;
    out[0] = id;
    put_le16(out + 1, chunks);
    put_le16(out + 3, size);
    *written = TRANSFER_REPLY_SIZE;
    trace_log("mbx U BlbDS %c r%u id%u", source, key, id);
    return DIAGNOSTIC_DONE;
}

uint16_t get_snapshot(CurrentRecord kind, uint8_t *out, uint16_t capacity)
{
    return read_current(kind, out, capacity);
}

static uint16_t read_stored(uint8_t key, uint8_t *out, uint16_t capacity)
{
    if (!out || !capacity)
        return 0;

    size_t size;
    switch (key) {
        case KEY_STICKS:
            return read_named(STICK_KEY, out, capacity);
        case KEY_IMU:
            return read_named(IMU_KEY, out, capacity);
        case KEY_FACTORY_STICKS:
            return read_named(FACTORY_STICK_KEY, out, capacity);
        case KEY_MAPPING ... KEY_LIGHTING - 1:
        case KEY_LIGHTING ... KEY_SLOT - 1:
            size = read_blob(key, out, capacity);
            if (size)
                return size;
            return read_default(key, out, capacity);
        case KEY_SLOT:
            *out = settings()->slot;
            return 1;
        case KEY_AUDIO ... KEY_MODE - 1: {
            const StorageKey *entry = storage_key(key);
            if (!entry)
                return 0;
            size = read_named(entry->name, out, capacity);
            if (size)
                return size;
            return read_default(key, out, capacity);
        }
        case KEY_GLOBAL:
            size = read_named(global_key, out, capacity);
            if (size >= sizeof(GlobalConfig))
                return sizeof(GlobalConfig);
            return read_default(key, out, capacity);
        case KEY_MODE:
            size = read_named(mode_key, out, capacity);
            if (size)
                return size;
            *out = settings()->mode;
            return 1;
        default:
            return 0;
    }
}

/* Only the selected slot has a live copy. Stored reads accept any slot. */
static uint16_t read_live(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint8_t slot = settings()->slot;
    if (!out || !capacity)
        return 0;

    switch (key) {
        case KEY_STICKS:
            return copy_out(out, capacity, stick_record(), sizeof(StickRecord));
        case KEY_IMU:
            return copy_out(out, capacity, published_gyro(), sizeof(GyroRecord));
        case KEY_LIGHTING ... KEY_SLOT - 1:
            if (key != (uint8_t)(KEY_LIGHTING + slot))
                break;
            return copy_out(out, capacity, lighting_data(), lighting_size());
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            if (key != (uint8_t)(KEY_MAPPING + slot))
                break;
            return copy_out(out, capacity, cache_data(), cache_size());
        case KEY_AUDIO ... KEY_MODE - 1:
            if (key != (uint8_t)(KEY_AUDIO + slot))
                break;
            return copy_out(out, capacity, haptic_profile(), sizeof(HapticProfile));
        case KEY_SLOT:
            *out = slot;
            return 1;
        case KEY_MODE:
            *out = settings()->mode;
            return 1;
        case KEY_GLOBAL:
            return copy_out(out, capacity, &settings()->global, sizeof(GlobalConfig));
        default:
            break;
    }
    return 0;
}

/* The operations of the settings group. A read fills the transfer buffer and
 * answers with a transfer id; the host then acknowledges the transfer, drops
 * it, or asks for one chunk again. */
enum {
    OP_READ_STORED = 0x41,     /* a record as flash holds it, by RecordId */
    OP_TRANSFER_COMMIT = 0x42, /* by transfer id */
    OP_TRANSFER_ABORT = 0x43,  /* by transfer id */
    OP_TRANSFER_RETRY = 0x44,  /* by transfer id and chunk number */
    OP_READ_LIVE = 0x46,       /* a record as it is in use, by RecordId */
    OP_READ_CURRENT = 0x47     /* a whole live structure, by CurrentRecord */
};

/* Where a request keeps its length and its arguments: one byte that names a
 * record or a transfer, and for a retry a little-endian chunk number after
 * it. The length counts from two bytes before the first argument. */
enum { REQUEST_LENGTH = 3, REQUEST_ID = 6, REQUEST_CHUNK = 7 };
enum { LENGTH_WITH_ID = 3, LENGTH_WITH_CHUNK = 5 };

static uint8_t transfer_result(uint8_t failed)
{
    return failed ? DIAGNOSTIC_NOT_READY : DIAGNOSTIC_DONE;
}

/* F, R and B identify flash records, live records and whole snapshots
 * respectively in the transfer log. The reply describes the queued blob. */
static uint8_t start_read(uint8_t op, uint8_t id, uint8_t *out, uint8_t capacity, uint8_t *written)
{
    uint16_t limit = 0;
    uint8_t *data = transfer_buffer(&limit);
    if (!data)
        return DIAGNOSTIC_NOT_READY;
    switch (op) {
        case OP_READ_STORED:
            return dispatch_blob(read_stored(id, data, limit), id, out, capacity, written, 'F');
        case OP_READ_LIVE:
            return dispatch_blob(read_live(id, data, limit), id, out, capacity, written, 'R');
        default:
            return dispatch_blob(read_current(id, data, limit), id, out, capacity, written, 'B');
    }
}

uint8_t read_settings(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                      uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case OP_READ_STORED:
        case OP_READ_LIVE:
        case OP_READ_CURRENT:
        case OP_TRANSFER_COMMIT:
        case OP_TRANSFER_ABORT:
            if (request[REQUEST_LENGTH] < LENGTH_WITH_ID)
                return DIAGNOSTIC_INVALID;
            break;
        case OP_TRANSFER_RETRY:
            if (request[REQUEST_LENGTH] < LENGTH_WITH_CHUNK)
                return DIAGNOSTIC_INVALID;
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }

    uint8_t id = request[REQUEST_ID];
    switch (op) {
        case OP_TRANSFER_COMMIT:
            return transfer_result(transfer_commit(id));
        case OP_TRANSFER_ABORT:
            return transfer_result(transfer_abort(id));
        case OP_TRANSFER_RETRY:
            return transfer_result(transfer_retry(id, get_le16(request + REQUEST_CHUNK)));
        default:
            return start_read(op, id, out, capacity, written);
    }
}
