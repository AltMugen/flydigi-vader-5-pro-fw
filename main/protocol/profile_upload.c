#include "protocol/profile_upload.h"
#include "base/crc.h"
#ifdef F5_DYNAMIC_LIGHTING
#include "system/dynamic_lighting.h"
#endif
#include "system/live_records.h"
#include "system/haptic_config.h"
#include "system/stick_config.h"
#include "system/rebound_config.h"
#include "system/settings.h"
#include <string.h>

static PROFILE_BUFFER Upload upload;
/* All small private records require a complete atomic upload. */
static uint32_t private_at_begin;
static uint32_t profile_at_begin;
static uint8_t private_written;
_Static_assert(HCFG_SIZE == 8 && DBCF_SIZE == 8 && RBCF_SIZE == 8, "private record coverage mask");

static bool private_kind(CurrentRecord kind)
{
    return kind == CURRENT_HAPTIC_CONFIG || kind == CURRENT_STICK_CONFIG ||
           kind == CURRENT_REBOUND_CONFIG;
}

static uint32_t private_generation(CurrentRecord kind)
{
    if (kind == CURRENT_HAPTIC_CONFIG)
        return hcfg_generation();
    return kind == CURRENT_STICK_CONFIG ? dbcf_generation() : rbcf_generation();
}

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
    if (private_kind(kind)) {
        uint16_t size = kind == CURRENT_HAPTIC_CONFIG  ? HCFG_SIZE
                        : kind == CURRENT_STICK_CONFIG ? DBCF_SIZE
                                                       : RBCF_SIZE;
        bool available = kind == CURRENT_HAPTIC_CONFIG  ? hcfg_available()
                         : kind == CURRENT_STICK_CONFIG ? dbcf_available()
                                                        : rbcf_available();
        if (expected.size != size || !available)
            return fail();
        supported = true;
        private_at_begin = private_generation(kind);
        private_written = 0;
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
    profile_at_begin = profile_generation();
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
    if (private_kind(upload.kind)) {
        if (upload.mode != UPLOAD_FULL || private_at_begin != private_generation(upload.kind))
            return fail();
        for (uint8_t i = 0; i < count; ++i)
            private_written |= 1u << (offset + i);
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
    profile_at_begin = profile_generation();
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
    if (private_kind(upload.kind))
        return fail();
    if (!splice_bytes(upload.data, &upload.used, sizeof(upload.data), offset, remove, bytes, count))
        return fail();
    return true;
}

bool profile_upload_commit(BlockDigest announced, BlockDigest *held)
{
    /* SS5 accepts a COMMIT with matching digest even when status is not OK.
     * Refuse a stale slot-scoped transfer with a nonmatching digest. The
     * private HCFG, DBCF and RBCF clients also track the echoed slot; an accepted
     * DBCF or RBCF commit is global and its queued save is independent of later slot
     * changes, but a pre-commit upload cannot apply after a slot reload. */
    bool private = private_kind(upload.kind);
    if (((upload.kind == CURRENT_MAPPING || upload.kind == CURRENT_LIGHTING || private) &&
         profile_at_begin != profile_generation()) ||
        (private && private_at_begin != private_generation(upload.kind))) {
        *held = (BlockDigest){0};
        return fail();
    }
    held->size = upload.used;
    held->crc = crc32(upload.data, upload.used);
    if (private && (upload.mode != UPLOAD_FULL || private_written != 0xff))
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
