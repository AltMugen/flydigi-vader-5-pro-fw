#include "transfer.h"

uint8_t *blob_buffer(uint16_t *capacity)
{
    return transfer_buffer(capacity);
}

uint8_t start_blob(uint16_t size, uint8_t *id, uint16_t *chunks)
{
    return transfer_start(size, id, chunks);
}

uint8_t retry_blob(uint8_t id, uint16_t chunk)
{
    return transfer_retry(id, chunk);
}

uint8_t abort_blob(uint8_t id)
{
    return transfer_abort(id);
}

uint8_t commit_blob(uint8_t id)
{
    return transfer_commit(id);
}

void release_blob(const void *data)
{
    release_buffer(data);
}
