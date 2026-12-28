#include "protocol/profiles.h"
#include "base/bytes.h"
#include "base/crc.h"
#include "base/trace.h"
#include "base/wire.h"
#include "mapping/format.h"
#include "profile/cache.h"
#include "protocol/command.h"
#include "protocol/handlers.h"
#include "protocol/profile_upload.h"
#include "protocol/transport.h"
#include "system/change_queue.h"
#include "system/modes.h"
#include "system/record_reads.h"
#include "system/settings.h"
#include "system/haptic_config.h"
#include "system/stick_config.h"
#include "system/rebound_config.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum { PAGE_SIZE = REPORT_SIZE - 12 };
/* The first payload byte of PROFILE_READ and of PROFILE_WRITE. */
typedef enum { READ_PAGE, READ_DIGEST } ReadOp;
typedef enum {
    BEGIN,
    WRITE,
    COMMIT,
    ABORT,
    BEGIN_DELTA = 0x10,
    SPLICE,
    NO_OPERATION = 0x100 /* not a byte: stands for an empty payload */
} WriteOp;

/* PROFILE_LIST and PROFILE_SELECT answer with a slot number, the CRC16 of
 * each slot's mapping and the CRC16 of the global settings. */
typedef struct __attribute__((packed)) {
    uint8_t slot;
    uint16_t mappings[SLOT_COUNT]; /* zero for a slot without one */
    uint16_t global;
} ChecksumList;

_Static_assert(sizeof(ChecksumList) == 11, "profile checksum list");

/* The generation belongs to the cached snapshot, not the live slot. */
static uint32_t read_generation;

/* What the profile commands keep between requests. */
static PROFILE_BUFFER struct {
    /* A3 caches one block by kind and profile generation. refresh() fills it;
     * kind and size mean something only while valid is set. */
    struct {
        uint8_t data[MAPPING_CAPACITY];
        uint16_t size;
        CurrentRecord kind;
        bool valid;
    } read;
    /* Set by notify_mapping(), cleared when send_mapping_notice() posts the
     * list. */
    bool notice_pending;
} profiles;

/* A3 and A4 answer in a layout of their own, not build_reply()'s: the
 * operation comes back first and the live slot rides along. */
typedef struct __attribute__((packed)) {
    uint8_t sync[2];
    uint8_t command;
    uint8_t op;     /* ReadOp or WriteOp */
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
static ProfileReply *start_reply(uint8_t *frame, uint8_t command, uint8_t op, ReplyStatus status,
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

/* Answers PROFILE_WRITE with what the upload holds. */
static int write_reply(WriteOp op, ReplyStatus status, uint8_t kind, BlockDigest held,
                       uint8_t *reply)
{
    ProfileReply *ack = start_reply(reply, PROFILE_WRITE, op, status, kind, held.size);
    ack->sum.crc = held.crc;
    finish_frame(reply);
    return REPORT_SIZE;
}

int profile_reset(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size)
        return reply_status(PROFILE_RESET, REPLY_BAD_LENGTH, reply);
    uint8_t mask = data[0]; /* a ResetMask */
    /* These two also put back the selected slot, and restart. */
    if (mask >= RESET_PROFILES)
        request_reset(mask);
    else
        request_record_reset(mask);
    trace_log("mbx U AF id=%02X post", mask);
    return reply_status(PROFILE_RESET, REPLY_OK, reply);
}

int profile_save(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size < 2)
        return reply_status(PROFILE_SAVE, REPLY_BAD_LENGTH, reply);
    uint8_t type = data[0], key = data[1];
    request_save(type, key);
    trace_log("mbx U A7 type=%u id=%02X post", type, key);
    return reply_status(PROFILE_SAVE, REPLY_OK, reply);
}

static uint16_t slot_crc(uint8_t slot)
{
    uint8_t header[MAPPING_HEADER]; /* the length, then the CRC */
    if (cache_header(slot, header))
        return get_le16(header + 2);
    return 0;
}

static ChecksumList profile_checksums(uint8_t selected)
{
    ChecksumList list = {.slot = selected};
    for (uint8_t slot = 0; slot < SLOT_COUNT; ++slot)
        list.mappings[slot] = slot_crc(slot);

    uint8_t bytes[4 + sizeof(GlobalConfig)];
    memcpy(bytes, "XMUL", 4);
    memcpy(bytes + 4, &settings()->global, sizeof(GlobalConfig));
    list.global = crc16(bytes, sizeof(bytes));
    return list;
}

static void profile_reply(uint8_t *reply)
{
    ChecksumList list = profile_checksums(settings()->slot);
    build_reply(PROFILE_LIST, REPLY_OK, &list, sizeof(list), reply);
}

int profile_list(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    profile_reply(reply);
    return REPORT_SIZE;
}

/* A2 shares the normal command queue but its storage work remains in the
 * settings task. The result is retained until there is room to send it. */
static struct {
    uint32_t generation;
    uint8_t slot;
    bool pending, complete, success;
} selection;

bool profile_selection_pending(void)
{
    return selection.pending;
}

int profile_select(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size)
        return reply_status(PROFILE_SELECT, REPLY_BAD_LENGTH, reply);
    uint8_t slot = data[0];
    if (slot >= SLOT_COUNT)
        return reply_status(PROFILE_SELECT, REPLY_BAD_VALUE, reply);
    if (selection.pending)
        return reply_status(PROFILE_SELECT, REPLY_UNAVAILABLE, reply);
    if (!request_host_slot(slot))
        return reply_status(PROFILE_SELECT, REPLY_UNAVAILABLE, reply);
    selection.slot = slot;
    selection.pending = true;
    selection.complete = false;
    trace_log("mbx U A2 s%u post", slot);
    return 0;
}

void profile_select_done(uint8_t slot, bool selected)
{
    if (!selection.pending || selection.complete || selection.slot != slot)
        return;
    selection.success = selected;
    selection.generation = profile_generation();
    selection.complete = true;
}

void send_profile_select_result(void)
{
    if (!selection.pending || !selection.complete || send_capacity(false) <= 0)
        return;
    uint8_t reply[REPORT_SIZE];
    uint8_t actual = settings()->slot;
    if (selection.success && selection.slot == actual &&
        selection.generation == profile_generation()) {
        ChecksumList list = profile_checksums(actual);
        build_reply(PROFILE_SELECT, REPLY_OK, &list, sizeof(list), reply);
    } else
        build_reply(PROFILE_SELECT, REPLY_FAILED, NULL, 0, reply);
    send_reply(reply);
    selection.pending = false;
}

/* A request for a slot is outstanding; avoid reusing per-slot data while its
 * owner is unresolved. A1 still reports the actual slot and abort can close
 * an older transfer. Global/independent public and private records remain. */
static bool slot_record(CurrentRecord kind)
{
    return kind == CURRENT_LIGHTING || kind == CURRENT_MAPPING || kind == CURRENT_HAPTICS ||
           kind == CURRENT_HAPTIC_CONFIG;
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

static int begin_upload(const BeginRequest *request, uint8_t *reply)
{
    uint8_t kind = request->kind;
    BlockDigest expected = {request->size, request->crc};
    if (!profile_upload_begin(kind, expected))
        return write_reply(BEGIN, REPLY_BAD_VALUE, kind, (BlockDigest){0}, reply);
    trace_log("mbx U A4full r%u len=%u", kind, expected.size);
    return write_reply(BEGIN, REPLY_OK, kind, expected, reply);
}

/* A count larger than the payload is cut to what arrived. */
static int write_chunk(const ChunkRequest *request, uint8_t size, uint8_t *reply)
{
    uint8_t available = size - sizeof(ChunkRequest);
    uint8_t count = request->count < available ? request->count : available;
    bool written = profile_upload_write(request->offset, request->bytes, count);
    const Upload *upload = profile_upload();
    return write_reply(WRITE, written ? REPLY_OK : REPLY_BAD_LENGTH, upload->kind,
                       (BlockDigest){upload->used, 0}, reply);
}

/* Answers with the size and CRC of the block the controller holds, also when
 * it turns the transfer down because they are not the ones the host named. */
static int begin_delta(const DeltaRequest *request, uint8_t *reply)
{
    uint8_t kind = request->kind;
    BlockDigest base = {request->base_size, request->base_crc};
    BlockDigest expected = {request->size, request->crc};
    BlockDigest held;
    if (!profile_upload_begin_delta(kind, base, expected, &held))
        return write_reply(BEGIN_DELTA, REPLY_BAD_VALUE, kind, held, reply);
    trace_log("mbx U A4delta r%u %u>%u", kind, base.size, expected.size);
    return write_reply(BEGIN_DELTA, REPLY_OK, kind, held, reply);
}

/* A count larger than the payload is cut to what arrived, as in a chunk. */
static int splice(const SpliceRequest *request, uint8_t size, uint8_t *reply)
{
    uint8_t available = size - sizeof(SpliceRequest);
    uint8_t count = request->count < available ? request->count : available;
    bool spliced = profile_upload_splice(request->offset, request->remove, request->bytes, count);
    const Upload *upload = profile_upload();
    if (!spliced)
        return write_reply(SPLICE, REPLY_BAD_LENGTH, upload->kind, (BlockDigest){upload->used, 0},
                           reply);
    ProfileReply *ack =
        start_reply(reply, PROFILE_WRITE, SPLICE, REPLY_OK, upload->kind, upload->used);
    ack->sum.offset = request->offset;
    finish_frame(reply);
    return REPORT_SIZE;
}

/* Answers with the size and CRC of what the buffer holds, also when they are
 * not the ones the host announced and the commit is turned down. */
static int commit_upload(const CommitRequest *request, uint8_t *reply)
{
    BlockDigest announced = {request->size, request->crc};
    BlockDigest held;
    bool applied = profile_upload_commit(announced, &held);
    return write_reply(COMMIT, applied ? REPLY_OK : REPLY_FAILED, profile_upload()->kind, held,
                       reply);
}

static int abort_upload(uint8_t *reply)
{
    profile_upload_abort();
    return write_reply(ABORT, REPLY_OK, 0, (BlockDigest){0}, reply);
}

/* Every operation has one payload size or a smallest one, and a chunk, a
 * splice and a commit need a transfer of the right mode. A request that does
 * not fit is answered as a bad length and leaves the transfer as it was. */
int profile_write(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    const Upload *upload = profile_upload();
    UploadMode mode = upload->mode;
    WriteOp op = size ? data[0] : NO_OPERATION;
    if (profile_selection_pending()) {
        uint8_t kind = upload->kind;
        if ((op == BEGIN || op == BEGIN_DELTA) && size >= 2)
            kind = data[1];
        if (op != ABORT && slot_record(kind)) {
            profile_upload_abort();
            return write_reply(op, REPLY_UNAVAILABLE, kind, (BlockDigest){0}, reply);
        }
    }
    switch (op) {
        case BEGIN:
            if (size == sizeof(BeginRequest))
                return begin_upload((const BeginRequest *)data, reply);
            break;
        case WRITE:
            if (mode == UPLOAD_FULL && size >= sizeof(ChunkRequest))
                return write_chunk((const ChunkRequest *)data, size, reply);
            break;
        case BEGIN_DELTA:
            if (size == sizeof(DeltaRequest))
                return begin_delta((const DeltaRequest *)data, reply);
            break;
        case SPLICE:
            if (mode == UPLOAD_DELTA && size >= sizeof(SpliceRequest))
                return splice((const SpliceRequest *)data, size, reply);
            break;
        case COMMIT:
            if ((mode == UPLOAD_FULL || mode == UPLOAD_DELTA) && size == sizeof(CommitRequest))
                return commit_upload((const CommitRequest *)data, reply);
            break;
        case ABORT:
            if (size == 1)
                return abort_upload(reply);
            break;
        default:
            break;
    }
    return reply_status(PROFILE_WRITE, REPLY_BAD_LENGTH, reply);
}

static void send_page(uint8_t *reply, ReplyStatus error, uint8_t kind, uint16_t total,
                      uint8_t index, const uint8_t *data, uint8_t count)
{
    ProfileReply *page = start_reply(reply, PROFILE_READ, READ_PAGE, error, kind, total);
    page->page.index = index;
    page->page.count = count;
    if (data && count)
        memcpy(page->page.bytes, data, count);
    finish_frame(reply);
}

static void send_digest(uint8_t *reply, ReplyStatus error, uint8_t kind, uint16_t total,
                        uint32_t crc)
{
    ProfileReply *digest = start_reply(reply, PROFILE_READ, READ_DIGEST, error, kind, total);
    digest->sum.crc = crc;
    finish_frame(reply);
}

static uint16_t refresh(uint8_t kind)
{
    uint16_t size = get_snapshot(kind, profiles.read.data, sizeof(profiles.read.data));
    if (!size) {
        profiles.read.valid = false;
        profiles.read.size = 0;
        return 0;
    }
    read_generation = profile_generation();
    profiles.read.valid = true;
    profiles.read.kind = kind;
    profiles.read.size = size;
    return size;
}

static void read_digest(uint8_t kind, uint8_t *reply)
{
    if (profile_selection_pending() && slot_record(kind)) {
        send_digest(reply, REPLY_UNAVAILABLE, kind, 0, 0);
        return;
    }
    uint16_t total = refresh(kind);
    if (!total) {
        send_digest(reply, REPLY_FAILED, kind, 0, 0);
        return;
    }
    uint32_t crc = crc32(profiles.read.data, total);
    send_digest(reply, REPLY_OK, kind, total, crc);
}

/* Page zero starts a new snapshot. Later pages read the same copy. */
static bool ensure_snapshot(uint8_t kind, uint8_t index)
{
    if (!index || !profiles.read.valid || profiles.read.kind != kind)
        return refresh(kind) != 0;

    return read_generation == profile_generation();
}

/* The PROFILE_READ payloads. */
typedef struct __attribute__((packed)) {
    uint8_t op;   /* READ_PAGE */
    uint8_t kind; /* CurrentRecord */
    uint8_t index;
    uint8_t count; /* bytes on every page; 0 or too many is a full page */
} PageRequest;

typedef struct __attribute__((packed)) {
    uint8_t op;   /* READ_DIGEST */
    uint8_t kind; /* CurrentRecord */
} DigestRequest;

_Static_assert(sizeof(PageRequest) == 4 && sizeof(DigestRequest) == 2, "profile read requests");

static void read_page(const PageRequest *request, uint8_t *reply)
{
    uint8_t kind = request->kind;
    uint8_t index = request->index;
    uint8_t count = request->count;
    if (count == 0 || count > PAGE_SIZE)
        count = PAGE_SIZE;

    if (profile_selection_pending() && slot_record(kind)) {
        send_page(reply, REPLY_UNAVAILABLE, kind, 0, index, NULL, 0);
        return;
    }
    uint8_t private_size = kind == CURRENT_HAPTIC_CONFIG    ? HCFG_SIZE
                           : kind == CURRENT_STICK_CONFIG   ? DBCF_SIZE
                           : kind == CURRENT_REBOUND_CONFIG ? RBCF_SIZE
                                                            : 0;
    if (private_size && (index || count < private_size)) {
        send_page(reply, REPLY_BAD_LENGTH, kind, private_size, index, NULL, 0);
        return;
    }
    if (!ensure_snapshot(kind, index)) {
        send_page(reply, REPLY_FAILED, kind, 0, index, NULL, 0);
        return;
    }
    uint16_t total = profiles.read.size;
    uint16_t offset = index * count;
    if (offset >= total) {
        send_page(reply, REPLY_BAD_LENGTH, kind, total, index, NULL, 0);
        return;
    }
    uint16_t remaining = total - offset;
    if (count > remaining)
        count = remaining;
    send_page(reply, REPLY_OK, kind, total, index, profiles.read.data + offset, count);
}

int profile_read(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (size >= sizeof(PageRequest) && data[0] == READ_PAGE) {
        read_page((const PageRequest *)data, reply);
        return REPORT_SIZE;
    }
    if (size == sizeof(DigestRequest) && data[0] == READ_DIGEST) {
        read_digest(((const DigestRequest *)data)->kind, reply);
        return REPORT_SIZE;
    }
    return reply_status(PROFILE_READ, REPLY_BAD_LENGTH, reply);
}

void notify_mapping(void)
{
    profiles.notice_pending = true;
}

void send_mapping_notice(void)
{
    if (!profiles.notice_pending)
        return;
    profiles.notice_pending = false;
    uint8_t frame[REPORT_SIZE];
    profile_reply(frame);
    send_reply(frame);
}
