#include "system/rebound_config.h"
#include "base/bytes.h"
#include "base/crc.h"
#include "input/stick_pipeline.h"
#include "storage/records.h"
#include <string.h>

/* The vendor global configuration remains exactly 80 bytes. This setting
 * applies to every slot, without altering the independent jitter control. */
static const char key[] = "f5.rbcf";
static const uint8_t default_config[RBCF_SIZE] = {'R', 'B', 'C', 'F', 1, 1, 0, 0};
enum { STORED_SIZE = RBCF_SIZE + 4 };
static bool loaded, requested;
/* Runtime status is read-only byte 6, persistent/write records keep it zero. */
static enum { RBCF_SETTLED, RBCF_PENDING, RBCF_FAILED } status;
static uint32_t generation;

typedef enum { RBCF_MISSING, RBCF_VALID, RBCF_INVALID } RbcfRead;

static bool valid(const uint8_t *data, uint16_t size)
{
    return data && size == RBCF_SIZE && !memcmp(data, default_config, 5) && data[5] <= 1 &&
           !data[6] && !data[7];
}

static RbcfRead read_config(uint8_t record[STORED_SIZE])
{
    StorageBlobResult result = read_named_blob(key, record, STORED_SIZE);
    if (result == STORAGE_BLOB_EMPTY)
        return RBCF_MISSING;
    if (result != STORAGE_BLOB_OK || !valid(record, RBCF_SIZE) ||
        get_le32(record + RBCF_SIZE) != crc32(record, RBCF_SIZE))
        return RBCF_INVALID;
    return RBCF_VALID;
}

void rbcf_load(void)
{
    ++generation;
    loaded = true;
    uint8_t record[STORED_SIZE];
    /* Missing, malformed or unreadable records must not disable the filter. */
    RbcfRead result = read_config(record);
    status = result == RBCF_INVALID ? RBCF_FAILED : RBCF_SETTLED;
    bool enabled = result != RBCF_VALID || record[5];
    stick_rebound_enable(enabled);
}

bool rbcf_available(void)
{
    return loaded && status != RBCF_PENDING;
}

uint32_t rbcf_generation(void)
{
    return generation;
}

uint16_t rbcf_export(uint8_t *out, uint16_t capacity)
{
    if (!loaded || !out || capacity < RBCF_SIZE)
        return 0;
    memcpy(out, default_config, RBCF_SIZE);
    out[5] = stick_rebound_enabled();
    out[6] = status;
    return RBCF_SIZE;
}

static bool persist(const uint8_t data[RBCF_SIZE])
{
    uint8_t record[STORED_SIZE], verify[STORED_SIZE];
    memcpy(record, data, RBCF_SIZE);
    put_le32(record + RBCF_SIZE, crc32(data, RBCF_SIZE));
    return write_named(key, record, sizeof record) && read_config(verify) == RBCF_VALID &&
           !memcmp(record, verify, sizeof record);
}

bool rbcf_commit(const uint8_t *data, uint16_t size)
{
    return valid(data, size) && rbcf_set_enabled(data[5]);
}

bool rbcf_set_enabled(bool enabled)
{
    if (!rbcf_available())
        return false;
    if (status == RBCF_SETTLED && enabled == stick_rebound_enabled())
        return true;
    requested = enabled;
    status = RBCF_PENDING;
    ++generation;
    return true;
}

/* The settings task owns writes. A successful A4 commit only queues the
 * requested policy; until verification the effective one stays unchanged. */
void rbcf_service(void)
{
    if (status != RBCF_PENDING)
        return;
    uint8_t data[RBCF_SIZE];
    memcpy(data, default_config, sizeof data);
    data[5] = requested;
    if (persist(data)) {
        stick_rebound_enable(requested);
        status = RBCF_SETTLED;
    } else {
        status = RBCF_FAILED;
    }
    ++generation;
}

bool rbcf_reset(void)
{
    ++generation;
    uint8_t record[STORED_SIZE];
    /* Global reset does not create an entry that was absent. */
    bool ok = read_config(record) == RBCF_MISSING || persist(default_config);
    status = ok ? RBCF_SETTLED : RBCF_FAILED;
    if (ok)
        stick_rebound_enable(true);
    return ok;
}
