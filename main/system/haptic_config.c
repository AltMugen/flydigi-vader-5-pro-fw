#include "system/haptic_config.h"
#include "base/bytes.h"
#include "base/crc.h"
#include "haptics/triggers.h"
#include "base/trace.h"
#include "haptics/source_policy.h"
#include "haptics/motor_stream.h"
#include "storage/records.h"
#include "system/modes.h"
#include <string.h>

/* The vendor HAPT and XMUL records stay byte-for-byte unchanged. These
 * private keys are per-slot and deliberately outside the numbered table. */
static const char *const keys[SLOT_COUNT] = {
    "f5.hcfg.0", "f5.hcfg.1", "f5.hcfg.2", "f5.hcfg.3"
};
static const uint8_t default_config[HCFG_SIZE] = {'H', 'C', 'F', 'G', 1, 0, 0, 0};
enum { STORED_SIZE = HCFG_SIZE + 4 };
static uint8_t selected;
static bool loaded;
static uint32_t generation;

static bool valid(const uint8_t *data, uint16_t size)
{
    return data && size == HCFG_SIZE && !memcmp(data, default_config, 5) &&
           data[5] <= HAPTIC_SOURCE_OFF && !data[6] && !data[7];
}

static void install(uint8_t policy)
{
    /* Silence the preceding source now; the input loop resumes only the
     * trigger outputs allowed under the new policy. Grips are untouched. */
    if (policy != haptic_source_policy()) {
        haptic_source_set(policy);
        motor_stream_cancel();
        triggers_silence();
    }
}

typedef enum { HCFG_MISSING, HCFG_VALID, HCFG_INVALID } HcfgRead;

static HcfgRead read_config(uint8_t slot, uint8_t record[STORED_SIZE])
{
    StorageBlobResult result = read_named_blob(keys[slot], record, STORED_SIZE);
    if (result == STORAGE_BLOB_EMPTY)
        return HCFG_MISSING;
    if (result != STORAGE_BLOB_OK || !valid(record, HCFG_SIZE) ||
        get_le32(record + HCFG_SIZE) != crc32(record, HCFG_SIZE))
        return HCFG_INVALID;
    return HCFG_VALID;
}

void hcfg_load(uint8_t slot)
{
    ++generation;
    loaded = slot < SLOT_COUNT;
    selected = slot;
    uint8_t record[STORED_SIZE];
    HcfgRead result = loaded ? read_config(slot, record) : HCFG_INVALID;
    if (result == HCFG_VALID)
        install(record[5]);
    else if (result == HCFG_MISSING)
        install(HAPTIC_SOURCE_AUTO);
    else {
        /* Present malformed or unavailable storage must not re-enable a
         * previously disabled trigger. An explicit verified edit can repair it. */
        install(HAPTIC_SOURCE_OFF);
        trace_log("HCFG invalid s%u; triggers off", slot);
    }
}

bool hcfg_available(void)
{
    return loaded;
}

uint32_t hcfg_generation(void)
{
    return generation;
}

uint16_t hcfg_export(uint8_t *out, uint16_t capacity)
{
    if (!loaded || !out || capacity < HCFG_SIZE)
        return 0;
    memcpy(out, default_config, HCFG_SIZE);
    out[5] = haptic_source_policy();
    return HCFG_SIZE;
}

static bool persist(uint8_t slot, const uint8_t data[HCFG_SIZE])
{
    uint8_t record[STORED_SIZE], verify[STORED_SIZE];
    memcpy(record, data, HCFG_SIZE);
    put_le32(record + HCFG_SIZE, crc32(data, HCFG_SIZE));
    return write_named(keys[slot], record, sizeof record) &&
           read_config(slot, verify) == HCFG_VALID &&
           !memcmp(record, verify, sizeof record);
}

bool hcfg_commit(uint8_t slot, const uint8_t *data, uint16_t size)
{
    if (!loaded || slot != selected || !valid(data, size))
        return false;
    uint8_t stored[STORED_SIZE];
    if (data[5] == haptic_source_policy() &&
        read_config(slot, stored) == HCFG_VALID && !memcmp(stored, data, HCFG_SIZE))
        return true;
    if (!persist(slot, data))
        return false;
    install(data[5]);
    ++generation;
    return true;
}

bool hcfg_reset(uint8_t slot)
{
    if (slot >= SLOT_COUNT)
        return true;
    ++generation;
    uint8_t record[STORED_SIZE];
    /* Do not create a flash entry just to reset an absent one. Existing
     * settings (including malformed entries) are replaced with a verified
     * default. */
    bool ok = read_config(slot, record) == HCFG_MISSING || persist(slot, default_config);
    if (ok && loaded && selected == slot)
        install(HAPTIC_SOURCE_AUTO);
    return ok;
}
