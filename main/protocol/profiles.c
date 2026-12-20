#include "protocol/profiles.h"
#include "base/crc.h"
#include "base/trace.h"
#include "base/wire.h"
#include "mapping/format.h"
#include "profile/current.h"
#include "protocol/command.h"
#include "protocol/transport.h"
#include "system/change_queue.h"
#include "system/settings.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum {
    PROFILE_LIST = 0xa1,
    PROFILE_SELECT = 0xa2,
    PROFILE_READ = 0xa3,
    PROFILE_WRITE = 0xa4,
    PROFILE_SAVE = 0xa7,
    PROFILE_RESET = 0xaf
};

enum { PAGE_SIZE = REPORT_SIZE - 12 };
/* The first payload byte of PROFILE_READ and of PROFILE_WRITE. */
enum { READ_PAGE, READ_DIGEST };
enum {
    BEGIN,
    WRITE,
    COMMIT,
    ABORT,
    BEGIN_DELTA = 0x10,
    SPLICE,
    NO_OPERATION = 0x100 /* not a byte: stands for an empty payload */
};

/* What set_snapshot() is told to wait before a committed block goes to flash. */
enum { SAVE_DELAY = 10000 };

/* 7.2.2.8 keeps the zero-initialized transfer buffers above the stack. */
#define PROFILE_BUFFER __attribute__((section(".profiles")))

/* A3 caches one block by kind. The slot in each reply is read live, so a
 * slot change can label later pages of the old block with the new slot.
 * refresh() fills it; kind and size mean something only while valid is set. */
typedef struct {
    uint8_t data[MAPPING_CAPACITY];
    uint16_t size;
    CurrentRecord kind;
    bool valid;
} ReadCache;

static PROFILE_BUFFER ReadCache read_cache;

typedef enum { UPLOAD_IDLE, UPLOAD_FULL, UPLOAD_DELTA } UploadMode;

/* The A4 transfer in progress. Full uploads can arrive out of order. In delta
 * mode the buffer starts with the current mapping, then each splice edits it
 * in place. A begin sets every field; the others mean something only while
 * mode is not UPLOAD_IDLE. */
typedef struct {
    uint8_t data[MAPPING_CAPACITY];
    UploadMode mode;
    CurrentRecord kind;
    uint16_t used; /* full: the highest byte written so far; delta: the current length */
    uint16_t expected_size;
    uint32_t expected_crc;
} Upload;

static PROFILE_BUFFER Upload upload;

/* Set by notify_mapping(), cleared when send_mapping_notice() posts the list. */
static PROFILE_BUFFER bool notice_pending;

/* A3 and A4 answer in a layout of their own, not build_reply()'s: the
 * operation comes back first and the live slot rides along. */
typedef struct __attribute__((packed)) {
    uint8_t sync[2];
    uint8_t command;
    uint8_t op;
    uint8_t status; /* ReplyStatus */
    uint8_t kind;   /* CurrentRecord */
    uint8_t slot;
    uint16_t size; /* of the whole block, or of what the upload holds so far */
    union {
        struct __attribute__((packed)) {
            uint8_t index;
            uint8_t count;
            uint8_t bytes[PAGE_SIZE];
        } page;
        struct __attribute__((packed)) {
            uint32_t crc;
            uint16_t offset; /* a splice echoes where it cut */
        } sum;
    };
    uint8_t checksum;
} ProfileReply;

_Static_assert(sizeof(ProfileReply) == REPORT_SIZE, "profile reply frame");
_Static_assert(offsetof(ProfileReply, page.bytes) == 11 && offsetof(ProfileReply, sum.offset) == 13,
               "profile reply fields");

/* Fills what every A3 and A4 reply shares. finish_frame() closes it. */
static ProfileReply *start_reply(uint8_t *frame, uint8_t command, uint8_t op, uint8_t status,
                                 uint8_t kind, uint16_t size)
{
    ProfileReply *reply = (ProfileReply *)frame;
    memset(frame, 0, REPORT_SIZE);
    start_frame(frame, command);
    reply->op = op;
    reply->status = status;
    reply->kind = kind;
    reply->slot = settings()->slot;
    reply->size = size;
    return reply;
}

static void profile_ack(uint8_t op, uint8_t status, uint8_t kind, uint16_t size, uint32_t crc,
                        uint8_t *reply)
{
    ProfileReply *ack = start_reply(reply, PROFILE_WRITE, op, status, kind, size);
    ack->sum.crc = crc;
    finish_frame(reply);
}

/* Drops the transfer in progress and tells the host why. */
static int fail_upload(uint8_t op, uint8_t status, uint8_t kind, uint16_t size, uint32_t crc,
                       uint8_t *reply)
{
    upload.mode = UPLOAD_IDLE;
    profile_ack(op, status, kind, size, crc, reply);
    return REPORT_SIZE;
}

static int profile_reset(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size) {
        build_reply(PROFILE_RESET, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    if (data[0] >= 0xfe)
        request_reset(data[0]);
    else
        request_record_reset(data[0]);
    trace_log("mbx U AF id=%02X post", data[0]);
    build_reply(PROFILE_RESET, 0, NULL, 0, reply);
    return REPORT_SIZE;
}

static int profile_save(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 2) {
        build_reply(PROFILE_SAVE, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    request_save(data[0], data[1]);
    trace_log("mbx U A7 type=%u id=%02X post", data[0], data[1]);
    build_reply(PROFILE_SAVE, 0, NULL, 0, reply);
    return REPORT_SIZE;
}

static uint16_t slot_crc(uint8_t slot)
{
    uint8_t header[4];
    if (mapping_header(slot, header) >= sizeof(header))
        return header[2] | header[3] << 8;
    return 0;
}

static uint8_t profile_checksums(uint8_t selected, uint8_t *out, uint16_t *size)
{
    memset(out, 0, 11);
    out[0] = selected;
    for (uint8_t slot = 0; slot < 4; ++slot) {
        uint16_t crc = slot_crc(slot);
        out[1 + 2 * slot] = crc;
        out[2 + 2 * slot] = crc >> 8;
    }

    uint8_t bytes[4 + sizeof(GlobalConfig)];
    memcpy(bytes, "XMUL", 4);
    memcpy(bytes + 4, &settings()->global, sizeof(GlobalConfig));
    uint16_t crc = crc16(bytes, sizeof(bytes));
    out[9] = crc;
    out[10] = crc >> 8;
    *size = 11;
    return 0;
}

static void profile_reply(uint8_t *reply)
{
    uint16_t size = 0;
    uint8_t checksums[11];
    uint8_t slot = settings()->slot;
    uint8_t result = profile_checksums(slot, checksums, &size);
    uint8_t status = 0;
    uint8_t length = 0;
    uint8_t *payload = NULL;
    if (result == 0 && size) {
        payload = checksums;
        length = size;
    } else {
        status = 4;
    }
    build_reply(PROFILE_LIST, status, payload, length, reply);
}

static int profile_list(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    profile_reply(reply);
    return REPORT_SIZE;
}

static int switch_reply(const char *message, uint8_t slot, const uint8_t *checksums, uint8_t size,
                        uint8_t *reply)
{
    trace_log(message, slot);
    build_reply(PROFILE_SELECT, 0, checksums, size, reply);
    return REPORT_SIZE;
}

static int profile_select(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    uint16_t length = 0;
    uint8_t checksums[11];
    if (!size) {
        build_reply(PROFILE_SELECT, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    if (data[0] >= 4) {
        build_reply(PROFILE_SELECT, 1, NULL, 0, reply);
        return REPORT_SIZE;
    }
    uint8_t current = settings()->slot;
    uint8_t slot = data[0];
    uint8_t result = profile_checksums(slot, checksums, &length);
    if (!result && length) {
        if (slot == current)
            return switch_reply("mbx U A2 s%u skip", slot, checksums, length, reply);
        request_slot(0, slot);
        return switch_reply("mbx U A2 s%u post", slot, checksums, length, reply);
    }
    build_reply(PROFILE_SELECT, 4, NULL, 0, reply);
    return REPORT_SIZE;
}

static int valid_transfer(uint8_t kind, unsigned length)
{
    return (kind == CURRENT_LIGHTING || kind == CURRENT_MAPPING) && length &&
           length <= sizeof(upload.data);
}

/* The PROFILE_WRITE payloads, one per operation. Each starts with the
 * operation byte. */
typedef struct __attribute__((packed)) {
    uint8_t op;
    uint8_t kind; /* CurrentRecord */
    uint16_t size;
    uint32_t crc;
} BeginRequest;

typedef struct __attribute__((packed)) {
    uint8_t op;
    uint16_t offset;
    uint8_t count;
    uint8_t bytes[];
} ChunkRequest;

typedef struct __attribute__((packed)) {
    uint8_t op;
    uint8_t kind;       /* CurrentRecord */
    uint16_t base_size; /* what the host believes the block is now */
    uint32_t base_crc;
    uint16_t size; /* what it will be after the splices */
    uint32_t crc;
    uint8_t unused[2];
} DeltaRequest;

typedef struct __attribute__((packed)) {
    uint8_t op;
    uint16_t offset;
    uint16_t remove;
    uint8_t count; /* of the bytes to put in place of the removed ones */
    uint8_t bytes[];
} SpliceRequest;

typedef struct __attribute__((packed)) {
    uint8_t op;
    uint16_t size;
    uint32_t crc;
} CommitRequest;

_Static_assert(sizeof(BeginRequest) == 8 && sizeof(ChunkRequest) == 4 &&
                   sizeof(DeltaRequest) == 16 && sizeof(SpliceRequest) == 6 &&
                   sizeof(CommitRequest) == 7,
               "profile write requests");

/* Starts a transfer that sends the whole block in chunks. */
static int begin_upload(const BeginRequest *request, uint8_t *reply)
{
    unsigned length = request->size;
    uint32_t crc = request->crc;
    uint8_t kind = request->kind;
    if (!valid_transfer(kind, length))
        return fail_upload(BEGIN, 1, kind, 0, 0, reply);
    upload.mode = UPLOAD_FULL;
    upload.kind = kind;
    upload.used = 0;
    upload.expected_size = length;
    upload.expected_crc = crc;
    memset(upload.data, 0, length);
    trace_log("mbx U A4full r%u len=%u", kind, length);
    profile_ack(BEGIN, 0, kind, length, crc, reply);
    return REPORT_SIZE;
}

/* Chunks may come in any order. A count larger than the payload is cut to
 * what arrived. */
static int write_chunk(const ChunkRequest *request, uint8_t size, uint8_t *reply)
{
    uint16_t offset = request->offset;
    uint8_t available = size - sizeof(ChunkRequest);
    uint8_t count = request->count < available ? request->count : available;
    if ((unsigned)offset + count > upload.expected_size ||
        (unsigned)offset + count > sizeof(upload.data))
        return fail_upload(WRITE, 2, upload.kind, upload.used, 0, reply);
    if (count)
        memcpy(upload.data + offset, request->bytes, count);
    uint16_t end = offset + count;
    if (end > upload.used)
        upload.used = end;
    profile_ack(WRITE, 0, upload.kind, upload.used, 0, reply);
    return REPORT_SIZE;
}

/* Starts a transfer that edits the current mapping in place. The host names
 * the size and CRC of the block it started from, and the transfer is turned
 * down when the controller holds something else. */
static int begin_delta(const DeltaRequest *request, uint8_t *reply)
{
    uint8_t kind = request->kind;
    uint16_t base_size = request->base_size;
    uint32_t base_crc = request->base_crc;
    uint16_t length = request->size;
    uint32_t crc = request->crc;
    if (kind != CURRENT_MAPPING || !length || length > sizeof(upload.data))
        return fail_upload(BEGIN_DELTA, 1, kind, 0, 0, reply);
    uint16_t current = get_snapshot(kind, upload.data, sizeof(upload.data));
    uint32_t actual = crc32(upload.data, current);
    if (!current || base_size != current || base_crc != actual)
        return fail_upload(BEGIN_DELTA, 1, kind, current, actual, reply);
    upload.mode = UPLOAD_DELTA;
    upload.kind = kind;
    upload.used = base_size;
    upload.expected_size = length;
    upload.expected_crc = crc;
    trace_log("mbx U A4delta r%u %u>%u", kind, base_size, length);
    profile_ack(BEGIN_DELTA, 0, kind, base_size, base_crc, reply);
    return REPORT_SIZE;
}

/* Puts count new bytes in place of remove bytes at offset, in a buffer that
 * holds *used bytes, and moves the tail to fit. Returns false and changes
 * nothing when the cut reaches past the end or the result is over capacity. */
static bool splice_bytes(uint8_t *buffer, uint16_t *used, uint16_t capacity, uint16_t offset,
                         uint16_t remove, const uint8_t *insert, uint8_t count)
{
    if (offset > *used || remove > (uint16_t)(*used - offset))
        return false;
    uint16_t length = *used - remove + count;
    if (length > capacity)
        return false;
    uint16_t from = offset + remove;
    uint16_t to = offset + count;
    memmove(buffer + to, buffer + from, *used - from);
    if (count)
        memcpy(buffer + offset, insert, count);
    *used = length;
    return true;
}

/* A count larger than the payload is cut to what arrived, as in a chunk. */
static int splice(const SpliceRequest *request, uint8_t size, uint8_t *reply)
{
    uint8_t available = size - sizeof(SpliceRequest);
    uint8_t count = request->count < available ? request->count : available;
    if (!splice_bytes(upload.data, &upload.used, sizeof(upload.data), request->offset,
                      request->remove, request->bytes, count))
        return fail_upload(SPLICE, 2, upload.kind, upload.used, 0, reply);
    ProfileReply *ack = start_reply(reply, PROFILE_WRITE, SPLICE, 0, upload.kind, upload.used);
    ack->sum.offset = request->offset;
    finish_frame(reply);
    return REPORT_SIZE;
}

/* The host repeats the size and CRC it announced. The block is applied only
 * when they also match what the buffer holds now. */
static int commit_upload(const CommitRequest *request, uint8_t *reply)
{
    uint16_t length = request->size;
    uint32_t crc = request->crc;
    uint32_t actual = crc32(upload.data, upload.used);
    uint8_t kind = upload.kind;
    if (length != upload.expected_size || crc != upload.expected_crc || length != upload.used ||
        crc != actual)
        return fail_upload(COMMIT, 4, kind, upload.used, actual, reply);
    if (set_snapshot(kind, upload.data, length, SAVE_DELAY))
        return fail_upload(COMMIT, 4, kind, upload.used, actual, reply);
    upload.mode = UPLOAD_IDLE;
    profile_ack(COMMIT, 0, kind, length, crc, reply);
    return REPORT_SIZE;
}

static int abort_upload(uint8_t *reply)
{
    upload.mode = UPLOAD_IDLE;
    profile_ack(ABORT, 0, 0, 0, 0, reply);
    return REPORT_SIZE;
}

/* Every operation has one payload size or a smallest one, and a chunk, a
 * splice and a commit need a transfer of the right mode. A request that does
 * not fit is answered as a bad length and leaves the transfer as it was. */
static int profile_write(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    switch (size ? data[0] : NO_OPERATION) {
        case BEGIN:
            if (size == sizeof(BeginRequest))
                return begin_upload((const BeginRequest *)data, reply);
            break;
        case WRITE:
            if (upload.mode == UPLOAD_FULL && size >= sizeof(ChunkRequest))
                return write_chunk((const ChunkRequest *)data, size, reply);
            break;
        case BEGIN_DELTA:
            if (size == sizeof(DeltaRequest))
                return begin_delta((const DeltaRequest *)data, reply);
            break;
        case SPLICE:
            if (upload.mode == UPLOAD_DELTA && size >= sizeof(SpliceRequest))
                return splice((const SpliceRequest *)data, size, reply);
            break;
        case COMMIT:
            if ((upload.mode == UPLOAD_FULL || upload.mode == UPLOAD_DELTA) &&
                size == sizeof(CommitRequest))
                return commit_upload((const CommitRequest *)data, reply);
            break;
        case ABORT:
            if (size == 1)
                return abort_upload(reply);
            break;
        default:
            break;
    }
    build_reply(PROFILE_WRITE, 2, NULL, 0, reply);
    return REPORT_SIZE;
}

static void send_page(uint8_t *reply, uint8_t error, uint8_t kind, uint16_t total, uint8_t index,
                      const uint8_t *data, uint8_t count)
{
    ProfileReply *page = start_reply(reply, PROFILE_READ, READ_PAGE, error, kind, total);
    page->page.index = index;
    page->page.count = count;
    if (data && count)
        memcpy(page->page.bytes, data, count);
    finish_frame(reply);
}

static void send_digest(uint8_t *reply, uint8_t error, uint8_t kind, uint16_t total, uint32_t crc)
{
    ProfileReply *digest = start_reply(reply, PROFILE_READ, READ_DIGEST, error, kind, total);
    digest->sum.crc = crc;
    finish_frame(reply);
}

static uint16_t refresh(uint8_t kind)
{
    uint16_t size = get_snapshot(kind, read_cache.data, sizeof(read_cache.data));
    if (!size) {
        read_cache.valid = false;
        read_cache.size = 0;
        return 0;
    }
    read_cache.valid = true;
    read_cache.kind = kind;
    read_cache.size = size;
    return size;
}

static void read_digest(const uint8_t *data, uint8_t *reply)
{
    uint8_t kind = data[1];
    uint16_t total = refresh(kind);
    if (!total) {
        send_digest(reply, 4, kind, 0, 0);
        return;
    }
    uint32_t crc = crc32(read_cache.data, total);
    send_digest(reply, 0, kind, total, crc);
}

/* Page zero starts a new snapshot. Later pages read the same copy. */
static int ensure_snapshot(uint8_t kind, uint8_t index)
{
    if (!index || !read_cache.valid || read_cache.kind != kind)
        return refresh(kind) != 0;

    return 1;
}

static int profile_read(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size >= 4 && data[0] == READ_PAGE) {
        uint8_t kind = data[1];
        uint8_t index = data[2];
        uint8_t count = data[3];
        if (count == 0 || count > PAGE_SIZE)
            count = PAGE_SIZE;

        if (!ensure_snapshot(kind, index)) {
            send_page(reply, 4, kind, 0, index, NULL, 0);
            return REPORT_SIZE;
        }
        uint16_t total = read_cache.size;
        uint16_t offset = index * count;
        if (offset >= total) {
            send_page(reply, 2, kind, total, index, NULL, 0);
            return REPORT_SIZE;
        }
        uint16_t remaining = total - offset;
        if (count > remaining)
            count = remaining;
        send_page(reply, 0, kind, total, index, read_cache.data + offset, count);
        return REPORT_SIZE;
    }
    if (size == 2 && data[0] == READ_DIGEST) {
        read_digest(data, reply);
        return REPORT_SIZE;
    }
    build_reply(PROFILE_READ, 2, NULL, 0, reply);
    return REPORT_SIZE;
}

void register_profile_commands(void)
{
    register_command(PROFILE_LIST, profile_list);
    register_command(PROFILE_SELECT, profile_select);
    register_command(PROFILE_READ, profile_read);
    register_command(PROFILE_WRITE, profile_write);
    register_command(PROFILE_SAVE, profile_save);
    register_command(PROFILE_RESET, profile_reset);
}

void notify_mapping(void)
{
    notice_pending = true;
}

void send_mapping_notice(void)
{
    if (!notice_pending)
        return;
    notice_pending = false;
    uint8_t frame[REPORT_SIZE];
    profile_reply(frame);
    post_frame(0, frame, 1);
}
