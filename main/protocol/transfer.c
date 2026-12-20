#include "protocol/transfer.h"
#include "base/trace.h"
#include "base/wire.h"
#include "protocol/command.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum {
    CHUNK_SIZE = 24,
    RETRY_COUNT = 5,     /* times a chunk is sent when the host asks for it again */
    RETRY_TIMEOUT = 500, /* ticks a transfer stays open after such a request */
    COMMIT_TIMEOUT = 200 /* ticks it stays open after its last chunk */
};

/* One large reply on its way to the host in chunks. record_transfer.c
 * fills data and starts the transfer; the protocol tick polls a chunk at a
 * time. */
static struct {
    /* Chunks are being sent, or the host may still ask for one again. */
    bool active;
    /* The ID of this transfer and of the one before it. IDs run from 1 to 255
     * and skip 0. */
    uint8_t id, last_id;
    /* Bytes of data, the chunks they make and the next chunk to send. */
    uint16_t size, chunks, next;
    /* A chunk the host asked for again, or -1, and how often it is still
     * sent. */
    int16_t retry;
    uint8_t repeats;
    /* Ticks until the transfer ends by itself; 0 while chunks remain. */
    uint16_t timeout;
    /* Ticks to skip before the next chunk. */
    uint8_t pause;
    uint8_t data[1024];
} transfer;

typedef struct __attribute__((packed)) {
    uint8_t sync[2], command;
    uint8_t length; /* of the ID, the index and the data */
    uint8_t id;
    uint16_t index;
    uint8_t data[CHUNK_SIZE];
    uint8_t checksum;
} ChunkFrame;

_Static_assert(sizeof(ChunkFrame) == REPORT_SIZE && offsetof(ChunkFrame, data) == 7,
               "transfer chunk frame");

static uint8_t chunk_length(uint16_t offset)
{
    uint16_t length = transfer.size - offset;
    return length > CHUNK_SIZE ? CHUNK_SIZE : length;
}

/* Fills the frame with one chunk of the running transfer. */
static void build_chunk(uint8_t *frame, uint16_t index)
{
    uint16_t offset = index * CHUNK_SIZE;
    uint8_t length = chunk_length(offset);
    memset(frame, 0, REPORT_SIZE);
    start_frame(frame, CMD_TRANSFER_CHUNK);
    ChunkFrame *chunk = (ChunkFrame *)frame;
    chunk->length = sizeof chunk->id + sizeof chunk->index + length;
    chunk->id = transfer.id;
    chunk->index = index;
    memcpy(chunk->data, &transfer.data[offset], length);
    finish_frame(frame);
}

uint8_t *transfer_buffer(uint16_t *capacity)
{
    if (transfer.active)
        return NULL;
    if (capacity)
        *capacity = sizeof(transfer.data);
    return transfer.data;
}

TransferStatus transfer_start(uint16_t size, uint8_t *id, uint16_t *chunks)
{
    if (transfer.active)
        return TRANSFER_BUSY;
    if (!size || size > sizeof(transfer.data))
        return TRANSFER_BAD_SIZE;
    transfer.active = true;
    uint8_t next = transfer.last_id + 1;
    transfer.id = next ? next : 1;
    transfer.last_id = transfer.id;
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
    return TRANSFER_OK;
}

TransferStatus transfer_retry(uint8_t id, uint16_t chunk)
{
    if (!transfer.active)
        return TRANSFER_NONE;
    if (transfer.id != id)
        return TRANSFER_WRONG_ID;
    if (chunk >= transfer.chunks)
        return TRANSFER_BAD_CHUNK;
    transfer.retry = (int16_t)chunk;
    transfer.repeats = RETRY_COUNT;
    transfer.timeout = RETRY_TIMEOUT;
    return TRANSFER_OK;
}

TransferStatus transfer_abort(uint8_t id)
{
    if (!transfer.active)
        return TRANSFER_NONE;
    if (transfer.id != id)
        return TRANSFER_WRONG_ID;
    transfer.active = false;
    trace_log("mbx U BlbAb");
    return TRANSFER_OK;
}

TransferStatus transfer_commit(uint8_t id)
{
    if (!transfer.active)
        return TRANSFER_NONE;
    if (transfer.id != id)
        return TRANSFER_WRONG_ID;
    transfer.timeout = 0;
    transfer.active = false;
    trace_log("mbx U BlbCmt id%u", id);
    return TRANSFER_OK;
}

bool transfer_active(void)
{
    return transfer.active;
}

uint8_t transfer_poll(uint8_t *frame, uint8_t capacity)
{
    if (!frame || capacity < REPORT_SIZE)
        return 0;
    if (!transfer.active)
        return 0;
    if (transfer.retry >= 0) {
        build_chunk(frame, transfer.retry);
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

    build_chunk(frame, transfer.next);
    ++transfer.next;
    if (transfer.next >= transfer.chunks && !transfer.timeout)
        transfer.timeout = COMMIT_TIMEOUT;
    transfer.pause = 1;
    return REPORT_SIZE;
}

void transfer_tick(void)
{
    if (transfer.active && transfer.timeout && !--transfer.timeout) {
        transfer.active = false;
        trace_log("mbx U BlbDone id%u", transfer.id);
    }
}
