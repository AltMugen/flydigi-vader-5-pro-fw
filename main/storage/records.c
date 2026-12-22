#include "storage/records.h"
#include "storage/keys.h"
#include <easyflash.h>
#include <stdbool.h>
#include <string.h>

#ifdef F5_DYNAMIC_LIGHTING
#include "mapping/format.h"
#include "system/modes.h"

static bool storage_is_ready;

/* A1 asks for all four CRCs at once. Looking up an absent slot scans
 * EasyFlash and can block input for tens of milliseconds. Remember absence
 * too, but never answer a full mapping read from this small index. */
typedef struct {
    uint8_t bytes[MAPPING_HEADER];
    uint8_t length;
    bool known;
} MappingHeader;

static MappingHeader headers[SLOT_COUNT];

static MappingHeader *mapping_header(uint8_t index)
{
    if (index < KEY_MAPPING || index >= KEY_MAPPING + SLOT_COUNT)
        return NULL;
    return &headers[index - KEY_MAPPING];
}

static void remember(MappingHeader *header, const void *data, uint16_t size, bool ok)
{
    header->known = ok;
    header->length = !data ? 0 : size < MAPPING_HEADER ? size : MAPPING_HEADER;
    if (ok && header->length)
        memcpy(header->bytes, data, header->length);
}
#endif

void storage_init(void)
{
#ifdef F5_DYNAMIC_LIGHTING
    storage_is_ready = easyflash_init() == EF_NO_ERR;
    memset(headers, 0, sizeof headers);
    if (storage_is_ready) {
        for (unsigned i = 0; i < SLOT_COUNT; ++i) {
            MappingHeader *h = &headers[i];
            const StorageKey *key = storage_key(KEY_MAPPING + i);
            h->length = ef_get_env_blob(key->name, h->bytes, MAPPING_HEADER, NULL);
            h->known = true;
        }
    }
#else
    easyflash_init();
#endif
}

#ifdef F5_DYNAMIC_LIGHTING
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
    bool ok = ef_set_env_blob(name, data, size) == EF_NO_ERR;
#ifdef F5_DYNAMIC_LIGHTING
    for (unsigned i = 0; i < SLOT_COUNT; ++i) {
        if (strcmp(name, storage_key(KEY_MAPPING + i)->name) == 0) {
            remember(&headers[i], data, size, ok);
            break;
        }
    }
#endif
    return ok;
}

uint16_t read_blob(uint8_t index, void *out, uint16_t capacity)
{
    const StorageKey *key = storage_key(index);
    if (!key)
        return 0;
#ifdef F5_DYNAMIC_LIGHTING
    MappingHeader *header = mapping_header(index);
    if (header && header->known && capacity == MAPPING_HEADER && out) {
        memcpy(out, header->bytes, header->length);
        return header->length;
    }
#endif
    return ef_get_env_blob(key->name, out, capacity, NULL);
}

bool write_blob(uint8_t index, const void *data, uint16_t size)
{
    const StorageKey *key = storage_key(index);
    if (!key)
        return false;
    return write_named(key->name, data, size);
}

bool delete_blob(uint8_t index)
{
    const StorageKey *key = storage_key(index);
    if (!key || !key->name)
        return false;
    bool ok = ef_del_env(key->name) == EF_NO_ERR;
#ifdef F5_DYNAMIC_LIGHTING
    MappingHeader *header = mapping_header(index);
    if (header)
        remember(header, NULL, 0, ok);
#endif
    return ok;
}
