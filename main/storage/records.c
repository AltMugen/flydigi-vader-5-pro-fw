#include "storage/records.h"
#include "storage/keys.h"
#include <easyflash.h>
#include <stdbool.h>
#include <string.h>

/* A1 asks for the head of all four mappings at once. Looking up an absent
 * slot scans EasyFlash and can hold the input loop for tens of milliseconds,
 * so the heads are kept here, absence included. A read of more than the head
 * always goes to flash. */
typedef struct {
    uint8_t bytes[BLOB_HEAD_SIZE];
    uint8_t length; /* 0 when the record is absent */
    bool known;     /* false until flash was read, and after a change it refused */
} BlobHead;

static BlobHead heads[BLOB_HEAD_SLOTS];
#ifdef F5_DYNAMIC_LIGHTING
static bool storage_is_ready;
#endif

static BlobHead *blob_head(uint8_t index)
{
    if (index < KEY_MAPPING || index >= KEY_MAPPING + BLOB_HEAD_SLOTS)
        return NULL;
    return &heads[index - KEY_MAPPING];
}

static void remember(BlobHead *head, const void *data, uint16_t size, bool ok)
{
    head->known = ok;
    head->length = !data ? 0 : size < BLOB_HEAD_SIZE ? size : BLOB_HEAD_SIZE;
    if (ok && head->length)
        memcpy(head->bytes, data, head->length);
}

void storage_init(void)
{
    memset(heads, 0, sizeof heads);
#ifdef F5_DYNAMIC_LIGHTING
    storage_is_ready = easyflash_init() == EF_NO_ERR;
    if (!storage_is_ready)
#else
    if (easyflash_init() != EF_NO_ERR)
#endif
        return;
    for (uint8_t i = 0; i < BLOB_HEAD_SLOTS; ++i) {
        BlobHead *head = &heads[i];
        head->length =
            ef_get_env_blob(storage_key(KEY_MAPPING + i)->name, head->bytes, BLOB_HEAD_SIZE, NULL);
        head->known = true;
    }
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
    /* A mapping is also written under its name, by profile/records.c. */
    for (uint8_t i = 0; i < BLOB_HEAD_SLOTS; ++i) {
        if (strcmp(name, storage_key(KEY_MAPPING + i)->name) == 0) {
            remember(&heads[i], data, size, ok);
            break;
        }
    }
    return ok;
}

uint16_t read_blob(uint8_t index, void *out, uint16_t capacity)
{
    const StorageKey *key = storage_key(index);
    if (!key)
        return 0;
    BlobHead *head = blob_head(index);
    if (head && head->known && capacity == BLOB_HEAD_SIZE && out) {
        memcpy(out, head->bytes, head->length);
        return head->length;
    }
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
    BlobHead *head = blob_head(index);
    if (head)
        remember(head, NULL, 0, ok);
    return ok;
}
