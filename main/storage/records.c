#include "storage/records.h"
#include "storage/keys.h"
#include <easyflash.h>
#include <stdbool.h>
#include <string.h>

#if defined(F5_EARLY_RECOVERY) || defined(F5_DYNAMIC_LIGHTING)
static bool storage_is_ready;
#endif

void storage_init(void)
{
#if defined(F5_EARLY_RECOVERY) || defined(F5_DYNAMIC_LIGHTING)
    storage_is_ready = easyflash_init() == EF_NO_ERR;
#else
    easyflash_init();
#endif
}

#if defined(F5_EARLY_RECOVERY) || defined(F5_DYNAMIC_LIGHTING)
bool storage_ready(void)
{
    return storage_is_ready;
}

StorageBlobResult read_named_blob(const char *name, void *out, uint16_t size)
{
    if (!storage_is_ready || !name || !out || !size)
        return STORAGE_BLOB_ERROR;
    size_t saved = 0;
    size_t got = ef_get_env_blob(name, out, size, &saved);
    if (saved == 0)
        return STORAGE_BLOB_EMPTY;
    if (saved != size || got != size)
        return STORAGE_BLOB_ERROR;
    return STORAGE_BLOB_OK;
}
#endif

uint16_t read_named(const char *name, void *out, uint16_t capacity)
{
    return ef_get_env_blob(name, out, capacity, NULL);
}

bool write_named(const char *name, const void *data, uint16_t size)
{
    return ef_set_env_blob(name, data, size) == EF_NO_ERR;
}

uint16_t read_blob(uint8_t index, void *out, uint16_t capacity)
{
    const StorageKey *key = storage_key(index);
    if (!key)
        return 0;
    return ef_get_env_blob(key->name, out, capacity, NULL);
}

bool write_blob(uint8_t index, const void *data, uint16_t size)
{
    const StorageKey *key = storage_key(index);
    if (!key)
        return false;
    return ef_set_env_blob(key->name, data, size) == EF_NO_ERR;
}

bool delete_blob(uint8_t index)
{
    const StorageKey *key = storage_key(index);
    if (!key || !key->name)
        return false;
    return ef_del_env(key->name) == EF_NO_ERR;
}
