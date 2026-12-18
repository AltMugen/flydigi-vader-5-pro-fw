#include "transfer.h"
#include "command.h"
#include "log.h"
#include <string.h>

extern const char trace_blob_abort[], trace_blob_commit[], trace_blob_done[];

enum { CHUNK_SIZE = 24, RETRY_COUNT = 5, RETRY_TIMEOUT = 500, COMMIT_TIMEOUT = 200 };

typedef struct {
    uint8_t active, id;
    uint16_t size, chunks, next;
    int16_t retry;
    uint8_t repeats;
    uint16_t timeout;
    uint8_t pause;
    uint8_t data[1024];
} Transfer;

typedef struct {
    uint8_t data[2048];
    uint8_t busy;
    uint8_t reserved[3];
} Upload;

static Transfer transfer;
static uint8_t next_id = 1;
Upload uploads[2];

static void build_chunk(uint8_t *frame, uint8_t id, uint16_t index,
                        const uint8_t *data, uint8_t length)
{
    memset(frame, 0, REPORT_SIZE);
    frame[0] = 0x5a;
    frame[1] = 0xa5;
    frame[2] = 0x39;
    frame[3] = 3 + length;
    frame[4] = id;
    frame[5] = index;
    frame[6] = index >> 8;
    if (length && data)
        memcpy(frame + 7, data, length);
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
}

uint8_t *transfer_buffer(uint16_t *capacity)
{
    if (transfer.active)
        return NULL;
    if (capacity)
        *capacity = sizeof(transfer.data);
    return transfer.data;
}

uint8_t transfer_start(uint16_t size, uint8_t *id, uint16_t *chunks)
{
    if (transfer.active)
        return 1;
    if (!size || size > sizeof(transfer.data))
        return 2;
    transfer.active = 1;
    transfer.id = next_id;
    uint8_t next = next_id + 1;
    next_id = next ? next : 1;
    transfer.size = size;
    transfer.chunks = (uint16_t)(size + CHUNK_SIZE - 1) / CHUNK_SIZE;
    transfer.next = 0;
    transfer.retry = -1;
    transfer.repeats = 0;
    transfer.timeout = 0;
    transfer.pause = 0;
    if (id)
        *id = transfer.id;
    if (chunks)
        *chunks = transfer.chunks;
    return 0;
}

uint8_t transfer_retry(uint8_t id, uint16_t chunk)
{
    if (transfer.active != 1)
        return 1;
    if (transfer.id != id)
        return 2;
    if (chunk >= transfer.chunks)
        return 3;
    transfer.retry = chunk;
    transfer.repeats = RETRY_COUNT;
    transfer.timeout = RETRY_TIMEOUT;
    return 0;
}

uint8_t transfer_abort(uint8_t id)
{
    if (!transfer.active)
        return 1;
    if (transfer.id != id)
        return 2;
    transfer.active = 0;
    trace_log(trace_blob_abort);
    return 0;
}

uint8_t transfer_commit(uint8_t id)
{
    if (transfer.active != 1)
        return 1;
    if (transfer.id != id)
        return 2;
    transfer.timeout = 0;
    transfer.active = 0;
    trace_log(trace_blob_commit, id);
    return 0;
}

uint8_t transfer_active(void)
{
    return transfer.active == 1;
}

static uint8_t chunk_length(uint16_t offset)
{
    uint16_t length = transfer.size - offset;
    return length > CHUNK_SIZE ? CHUNK_SIZE : length;
}

uint8_t transfer_poll(uint8_t *frame, uint8_t capacity)
{
    if (!frame || capacity < REPORT_SIZE)
        return 0;
    if (transfer.active != 1)
        return 0;
    if (transfer.retry >= 0) {
        uint16_t index = transfer.retry;
        uint16_t offset = index * CHUNK_SIZE;
        build_chunk(frame, transfer.id, index, &transfer.data[offset], chunk_length(offset));
        if (transfer.repeats)
            --transfer.repeats;
        if (!transfer.repeats)
            transfer.retry = -1;
        return REPORT_SIZE;
    }
    if (transfer.next >= transfer.chunks) {
        if (!transfer.timeout)
            transfer.timeout = COMMIT_TIMEOUT;
        return 0;
    }
    if (transfer.pause) {
        --transfer.pause;
        return 0;
    }

    uint16_t index = transfer.next;
    uint16_t offset = index * CHUNK_SIZE;
    build_chunk(frame, transfer.id, index, &transfer.data[offset], chunk_length(offset));
    ++transfer.next;
    if (transfer.next >= transfer.chunks && !transfer.timeout)
        transfer.timeout = COMMIT_TIMEOUT;
    transfer.pause = 1;
    return REPORT_SIZE;
}

void transfer_tick(void)
{
    if (transfer.active == 1 && transfer.timeout && !--transfer.timeout) {
        transfer.active = 0;
        trace_log(trace_blob_done, transfer.id);
    }
}

void release_buffer(const void *data)
{
    for (unsigned i = 0; i < 2; ++i) {
        if (uploads[i].data == data) {
            uploads[i].busy = 0;
            return;
        }
    }
}
