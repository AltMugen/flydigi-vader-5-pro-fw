#include "records.h"
#include <easyflash.h>

uint16_t read_blob(uint8_t index, void *out, uint16_t capacity)
{
    const StorageKey *key = storage_key(index);
    if (!key || !out)
        return 0;
    return ef_get_env_blob(key->name, out, capacity, NULL);
}

int write_blob(uint8_t index, const void *data, uint16_t size)
{
    const StorageKey *key = storage_key(index);
    if (!key || !data)
        return -1;
    return ef_set_env_blob(key->name, data, size) == EF_NO_ERR ? 0 : -2;
}

int delete_blob(uint8_t index)
{
    const StorageKey *key = storage_key(index);
    if (!key || !key->name)
        return -1;
    return ef_del_env(key->name) == EF_NO_ERR ? 0 : -2;
}
