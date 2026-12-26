#include "protocol/profile_upload.h"
#include "base/crc.h"
#ifdef F5_DYNAMIC_LIGHTING
#include "system/dynamic_lighting.h"
#endif
#include "system/live_records.h"
#include "system/haptic_config.h"
#include <string.h>

static PROFILE_BUFFER Upload upload;
static uint32_t hcfg_at_begin;
static uint8_t hcfg_written;

const Upload *profile_upload(void)
{
    return &upload;
}

static bool fail(void)
{
    upload.mode = UPLOAD_IDLE;
    return false;
}

bool profile_upload_begin(CurrentRecord kind, BlockDigest expected)
{
    bool supported = kind == CURRENT_LIGHTING || kind == CURRENT_MAPPING;
    if (kind == CURRENT_HAPTIC_CONFIG) {
        if (expected.size != HCFG_SIZE || !hcfg_available())
            return fail();
        supported = true;
        hcfg_at_begin = hcfg_generation();
        hcfg_written = 0;
    }
#ifdef F5_DYNAMIC_LIGHTING
    supported = supported || kind == CURRENT_DYNAMIC_LIGHTING ||
                kind == CURRENT_DYNAMIC_REACTIONS ||
                (kind == CURRENT_ANIMATION && expected.size == ANIMATION_RECORD_SIZE);
    if (kind == CURRENT_DYNAMIC_LIGHTING && expected.size != dynamic_lighting_encoded_size())
        return fail();
    if (kind == CURRENT_DYNAMIC_REACTIONS &&
        expected.size != dynamic_lighting_reactions_encoded_size())
        return fail();
#endif
    if (!supported || !expected.size || expected.size > sizeof(upload.data))
        return fail();
    upload.mode = UPLOAD_FULL;
    upload.kind = kind;
    upload.used = 0;
    upload.expected = expected;
    memset(upload.data, 0, expected.size);
    return true;
}

bool profile_upload_write(uint16_t offset, const uint8_t *bytes, uint8_t count)
{
    if ((unsigned)offset + count > upload.expected.size ||
        (unsigned)offset + count > sizeof(upload.data))
        return fail();
    if (upload.kind == CURRENT_HAPTIC_CONFIG) {
        if (upload.mode != UPLOAD_FULL || hcfg_at_begin != hcfg_generation())
            return fail();
        for (uint8_t i = 0; i < count; ++i)
            hcfg_written |= 1u << (offset + i);
    }
    if (count)
        memcpy(upload.data + offset, bytes, count);
    uint16_t end = offset + count;
    if (end > upload.used)
        upload.used = end;
    return true;
}

bool profile_upload_begin_delta(CurrentRecord kind, BlockDigest base, BlockDigest expected,
                                BlockDigest *held)
{
    *held = (BlockDigest){0};
    if (kind != CURRENT_MAPPING || !expected.size || expected.size > sizeof(upload.data))
        return fail();
    held->size = get_snapshot(kind, upload.data, sizeof(upload.data));
    held->crc = crc32(upload.data, held->size);
    if (!held->size || base.size != held->size || base.crc != held->crc)
        return fail();
    upload.mode = UPLOAD_DELTA;
    upload.kind = kind;
    upload.used = base.size;
    upload.expected = expected;
    return true;
}

/* Puts count new bytes in place of remove bytes at offset, in a buffer that
 * holds *used bytes, and moves the tail to fit. Returns false and changes
 * nothing when the cut reaches past the end or the result is over capacity. */
static bool splice_bytes(uint8_t *buffer, uint16_t *used, uint16_t capacity, uint16_t offset,
                         uint16_t remove, const uint8_t *insert, uint8_t count)
{
    if (offset > *used || remove > (uint16_t)(*used - offset))
        return false;
    uint16_t length = *used - remove + count;
    if (length > capacity)
        return false;
    uint16_t from = offset + remove;
    uint16_t to = offset + count;
    memmove(buffer + to, buffer + from, *used - from);
    if (count)
        memcpy(buffer + offset, insert, count);
    *used = length;
    return true;
}

bool profile_upload_splice(uint16_t offset, uint16_t remove, const uint8_t *bytes, uint8_t count)
{
    if (upload.kind == CURRENT_HAPTIC_CONFIG)
        return fail();
    if (!splice_bytes(upload.data, &upload.used, sizeof(upload.data), offset, remove, bytes, count))
        return fail();
    return true;
}

bool profile_upload_commit(BlockDigest announced, BlockDigest *held)
{
    held->size = upload.used;
    held->crc = crc32(upload.data, upload.used);
    if (upload.kind == CURRENT_HAPTIC_CONFIG &&
        (upload.mode != UPLOAD_FULL || hcfg_at_begin != hcfg_generation() || hcfg_written != 0xff))
        return fail();
    if (announced.size != upload.expected.size || announced.crc != upload.expected.crc ||
        announced.size != held->size || announced.crc != held->crc)
        return fail();
    if (!set_snapshot(upload.kind, upload.data, announced.size, SAVE_LATER))
        return fail();
    upload.mode = UPLOAD_IDLE;
    return true;
}

void profile_upload_abort(void)
{
    upload.mode = UPLOAD_IDLE;
}
