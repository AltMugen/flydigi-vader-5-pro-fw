#include "protocol/record_transfer.h"
#include "base/bytes.h"
#include "base/trace.h"
#include "protocol/command.h"
#include "protocol/transfer.h"
#include "system/record_reads.h"

/* The operations of the settings group. A read fills the transfer buffer and
 * answers with a transfer id; the host then acknowledges the transfer, drops
 * it, or asks for one chunk again. */
enum {
    OP_READ_STORED = 0x41,     /* a record as flash holds it, by RecordId */
    OP_TRANSFER_COMMIT = 0x42, /* by transfer id */
    OP_TRANSFER_ABORT = 0x43,  /* by transfer id */
    OP_TRANSFER_RETRY = 0x44,  /* by transfer id and chunk number */
    OP_READ_LIVE = 0x46,       /* a record as it is in use, by RecordId */
    OP_READ_CURRENT = 0x47     /* a whole live structure, by CurrentRecord */
};

/* Where a request keeps its length and its arguments: one byte that names a
 * record or a transfer, and for a retry a little-endian chunk number after
 * it. The length counts from two bytes before the first argument. */
enum { REQUEST_LENGTH = 3, REQUEST_ID = 6, REQUEST_CHUNK = 7 };
enum { LENGTH_WITH_ID = 3, LENGTH_WITH_CHUNK = 5 };

/* The reply to a read. */
typedef struct __attribute__((packed)) {
    uint8_t id;
    uint16_t chunks, bytes; /* how many will follow */
} TransferReply;

_Static_assert(sizeof(TransferReply) == 5, "transfer reply");

/* What an operation answers when it is done; otherwise a DiagnosticStatus. */
enum { DIAGNOSTIC_DONE = 0 };

static uint8_t dispatch_blob(uint16_t size, uint8_t key, uint8_t *out, uint8_t capacity,
                             uint8_t *written, uint8_t source)
{
    uint8_t id = 0;
    uint16_t chunks = 0;
    if (capacity < sizeof(TransferReply) || !size || transfer_start(size, &id, &chunks))
        return DIAGNOSTIC_NOT_READY;
    *(TransferReply *)out = (TransferReply){.id = id, .chunks = chunks, .bytes = size};
    *written = sizeof(TransferReply);
    trace_log("mbx U BlbDS %c r%u id%u", source, key, id);
    return DIAGNOSTIC_DONE;
}

static uint8_t transfer_result(uint8_t failed)
{
    return failed ? DIAGNOSTIC_NOT_READY : DIAGNOSTIC_DONE;
}

/* F, R and B identify flash records, live records and whole snapshots
 * respectively in the transfer log. The reply describes the queued blob. */
static uint8_t start_read(uint8_t op, uint8_t id, uint8_t *out, uint8_t capacity, uint8_t *written)
{
    uint16_t limit = 0;
    uint8_t *data = transfer_buffer(&limit);
    if (!data)
        return DIAGNOSTIC_NOT_READY;
    switch (op) {
        case OP_READ_STORED:
            return dispatch_blob(read_stored(id, data, limit), id, out, capacity, written, 'F');
        case OP_READ_LIVE:
            return dispatch_blob(read_live(id, data, limit), id, out, capacity, written, 'R');
        default:
            return dispatch_blob(get_snapshot(id, data, limit), id, out, capacity, written, 'B');
    }
}

uint8_t read_settings(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                      uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case OP_READ_STORED:
        case OP_READ_LIVE:
        case OP_READ_CURRENT:
        case OP_TRANSFER_COMMIT:
        case OP_TRANSFER_ABORT:
            if (request[REQUEST_LENGTH] < LENGTH_WITH_ID)
                return DIAGNOSTIC_INVALID;
            break;
        case OP_TRANSFER_RETRY:
            if (request[REQUEST_LENGTH] < LENGTH_WITH_CHUNK)
                return DIAGNOSTIC_INVALID;
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }

    uint8_t id = request[REQUEST_ID];
    switch (op) {
        case OP_TRANSFER_COMMIT:
            return transfer_result(transfer_commit(id));
        case OP_TRANSFER_ABORT:
            return transfer_result(transfer_abort(id));
        case OP_TRANSFER_RETRY:
            return transfer_result(transfer_retry(id, get_le16(request + REQUEST_CHUNK)));
        default:
            return start_read(op, id, out, capacity, written);
    }
}
