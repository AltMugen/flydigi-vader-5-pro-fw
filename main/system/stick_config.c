#include "system/stick_config.h"
#include "base/bytes.h"
#include "base/crc.h"
#include "input/stick_pipeline.h"
#include "storage/records.h"
#include <string.h>

/* The vendor global configuration remains exactly 80 bytes. This setting
 * applies to every slot, like the stock hardware filter and SS4 control. */
static const char key[] = "f5.dbcf";
static const uint8_t default_config[DBCF_SIZE] = {'D', 'B', 'C', 'F', 1, 1, 0, 0};
enum { STORED_SIZE = DBCF_SIZE + 4 };
static bool loaded, requested;
/* Runtime status is read-only byte 6, persistent/write records keep it zero. */
static enum { DBCF_SETTLED, DBCF_PENDING, DBCF_FAILED } status;
static uint32_t generation;

typedef enum { DBCF_MISSING, DBCF_VALID, DBCF_INVALID } DbcfRead;

static bool valid(const uint8_t *data, uint16_t size)
{
    return data && size == DBCF_SIZE && !memcmp(data, default_config, 5) && data[5] <= 1 &&
           !data[6] && !data[7];
}

static DbcfRead read_config(uint8_t record[STORED_SIZE])
{
    StorageBlobResult result = read_named_blob(key, record, STORED_SIZE);
    if (result == STORAGE_BLOB_EMPTY)
        return DBCF_MISSING;
    if (result != STORAGE_BLOB_OK || !valid(record, DBCF_SIZE) ||
        get_le32(record + DBCF_SIZE) != crc32(record, DBCF_SIZE))
        return DBCF_INVALID;
    return DBCF_VALID;
}

void dbcf_load(void)
{
    ++generation;
    loaded = true;
    uint8_t record[STORED_SIZE];
    /* Missing, malformed or unreadable records must not disable the filter. */
    DbcfRead result = read_config(record);
    status = result == DBCF_INVALID ? DBCF_FAILED : DBCF_SETTLED;
    bool enabled = result != DBCF_VALID || record[5];
    stick_debounce_enable(enabled);
}

bool dbcf_available(void)
{
    return loaded && status != DBCF_PENDING;
}

uint32_t dbcf_generation(void)
{
    return generation;
}

uint16_t dbcf_export(uint8_t *out, uint16_t capacity)
{
    if (!loaded || !out || capacity < DBCF_SIZE)
        return 0;
    memcpy(out, default_config, DBCF_SIZE);
    out[5] = stick_debounce_enabled();
    out[6] = status;
    return DBCF_SIZE;
}

static bool persist(const uint8_t data[DBCF_SIZE])
{
    uint8_t record[STORED_SIZE], verify[STORED_SIZE];
    memcpy(record, data, DBCF_SIZE);
    put_le32(record + DBCF_SIZE, crc32(data, DBCF_SIZE));
    return write_named(key, record, sizeof record) && read_config(verify) == DBCF_VALID &&
           !memcmp(record, verify, sizeof record);
}

bool dbcf_commit(const uint8_t *data, uint16_t size)
{
    return valid(data, size) && dbcf_set_enabled(data[5]);
}

bool dbcf_set_enabled(bool enabled)
{
    if (!dbcf_available())
        return false;
    if (status == DBCF_SETTLED && enabled == stick_debounce_enabled())
        return true;
    requested = enabled;
    status = DBCF_PENDING;
    ++generation;
    return true;
}

/* The settings task owns writes. A successful A4 commit only queues the
 * requested policy; until verification the effective one stays unchanged. */
void dbcf_service(void)
{
    if (status != DBCF_PENDING)
        return;
    uint8_t data[DBCF_SIZE];
    memcpy(data, default_config, sizeof data);
    data[5] = requested;
    if (persist(data)) {
        stick_debounce_enable(requested);
        status = DBCF_SETTLED;
    } else {
        status = DBCF_FAILED;
    }
    ++generation;
}

bool dbcf_reset(void)
{
    ++generation;
    uint8_t record[STORED_SIZE];
    /* Global reset does not create an entry that was absent. */
    bool ok = read_config(record) == DBCF_MISSING || persist(default_config);
    status = ok ? DBCF_SETTLED : DBCF_FAILED;
    if (ok)
        stick_debounce_enable(true);
    return ok;
}
