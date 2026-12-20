#include "storage/records.h"
#include "storage/keys.h"
#include <easyflash.h>
#include <stdbool.h>
#include <string.h>

void storage_init(void)
{
    easyflash_init();
}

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
    if (!key || !out)
        return 0;
    return ef_get_env_blob(key->name, out, capacity, NULL);
}

bool write_blob(uint8_t index, const void *data, uint16_t size)
{
    const StorageKey *key = storage_key(index);
    if (!key || !data)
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
