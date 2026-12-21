/* The diagnostic commands, 0x30 to 0x3d, which do not go through the command
 * table. */
#include "protocol/diagnostic_commands.h"
#include "base/trace.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/injection.h"
#include "protocol/record_transfer.h"
#include "protocol/snapshot.h"
#include "protocol/test_stream.h"
#include "system/settings.h"
#include <stddef.h>
#include <string.h>

static const char trace_core_inject[] = "CORE inj a%02X op%02X st%02X";
static const char trace_system_version[] = "mbx S Ver %04X %s";
static const char firmware_build[] = "V7228 17:29:39";

enum { VERSION = 0x7228, BUILD_LENGTH = sizeof firmware_build - 1 };

/* Where a request keeps its fields. LEGACY_SYSTEM has no group, so its
 * operation and arguments sit a byte earlier. */
enum { REQUEST_GROUP = 4, REQUEST_OP = 5, REQUEST_ARGS = 6 };
enum { SYSTEM_OP = 4, SYSTEM_ARGS = 5 };

/* A LEGACY_DIAGNOSTIC reply starts with the group, the operation and a
 * DiagnosticStatus, and the result follows. */
enum {
    RESULT_GROUP,
    RESULT_OP,
    RESULT_STATUS,
    RESULT_HEADER,
    RESULT_ROOM = MAX_REQUEST - RESULT_HEADER
};

/* The groups of LEGACY_DIAGNOSTIC. */
enum {
    DIAG_CORE = 0,
    DIAG_SETTINGS = 1,
    DIAG_EMPTY_8 = 8, /* these two answer one empty status, see read_empty_group() */
    DIAG_EMPTY_9 = 9
};

/* The only operation of the two empty groups, and the size of its answer. */
enum { EMPTY_STATUS = 0x10, EMPTY_STATUS_SIZE = 8 };

/* The operations of DIAG_CORE. Each takes a group of its own as its first
 * argument: of the snapshots, or of the injections for CORE_INJECT. */
enum { CORE_SNAPSHOT = 0x80, CORE_INJECT = 0x81, CORE_SUBSCRIBE = 0x82 };

/* The operations of LEGACY_SYSTEM. */
enum { SYSTEM_ECHO = 1, SYSTEM_VERSION = 2, SYSTEM_TRACE_FLAGS = 6, SYSTEM_TRACE_SUPPRESSED = 7 };

/* The reply to LEGACY_SYSTEM. It ends after the field that the operation
 * answers with. */
typedef struct __attribute__((packed)) {
    uint8_t op;
    uint8_t status; /* DIAGNOSTIC_OK, or DIAGNOSTIC_UNKNOWN */
    union {
        uint8_t echo[2];
        struct __attribute__((packed)) {
            uint16_t version;
            uint8_t build_length;
            char build[BUILD_LENGTH];
        } firmware;
        uint16_t trace_flags;
        uint8_t trace_suppressed; /* TRACE_SUPPRESSED or 0 */
    };
} SystemReply;

enum { SYSTEM_HEADER = offsetof(SystemReply, echo) };

_Static_assert(SYSTEM_HEADER == 2 && offsetof(SystemReply, firmware.build) == 5,
               "system reply fields");
_Static_assert(sizeof(SystemReply) <= MAX_REQUEST, "system reply size");

/* What SYSTEM_TRACE_SUPPRESSED answers while the trace is held back. */
enum { TRACE_SUPPRESSED = 2 };

void legacy_frame(uint8_t *frame, uint8_t command, const void *payload, uint8_t size)
{
    memset(frame, 0, REPORT_SIZE);
    start_frame(frame, command);
    /* The fields of a request, with a length that counts the payload alone. */
    RequestFrame *fields = (RequestFrame *)frame;
    fields->length = size;
    if (payload && size)
        memcpy(fields->payload, payload, size > MAX_REQUEST ? MAX_REQUEST : size);
    finish_frame(frame);
}

/* A request shorter than the field reads as zero there. */
static uint8_t request_byte(const uint8_t *packet, unsigned size, unsigned index)
{
    return size > index ? packet[index] : 0;
}

static DiagnosticStatus core_request(uint8_t op, const uint8_t *request, unsigned size,
                                     uint8_t *out, uint8_t *written)
{
    const uint8_t *args = request + REQUEST_ARGS;
    switch (op) {
        case CORE_SNAPSHOT:
            if (size < REQUEST_ARGS + 1)
                return DIAGNOSTIC_INVALID;
            return snapshot(args[0], args + 1, size - (REQUEST_ARGS + 1), out, RESULT_ROOM,
                            written);
        case CORE_INJECT: {
            if (size < REQUEST_ARGS + 2)
                return DIAGNOSTIC_INVALID;
            DiagnosticStatus status = inject(args[0], args[1], args + 2, size - (REQUEST_ARGS + 2),
                                             out, RESULT_ROOM, written);
            trace_log(trace_core_inject, args[0], args[1], status);
            return status;
        }
        case CORE_SUBSCRIBE:
            if (size < REQUEST_ARGS + 3)
                return DIAGNOSTIC_INVALID;
            return subscribe(args[0], args[1], args[2] != 0);
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

/* Groups 8 and 9 implement only the empty status reply. Kept from the
 * factory image, where they do no more than this; a host can reach them. */
static DiagnosticStatus read_empty_group(uint8_t op, const uint8_t *request, uint8_t size,
                                         uint8_t *out, uint8_t capacity, uint8_t *written)
{
    *written = 0;
    if (op != EMPTY_STATUS)
        return DIAGNOSTIC_UNKNOWN;
    if (capacity < EMPTY_STATUS_SIZE)
        return DIAGNOSTIC_NOT_READY;
    memset(out, 0, EMPTY_STATUS_SIZE);
    *written = EMPTY_STATUS_SIZE;
    return DIAGNOSTIC_OK;
}

/* The groups other than DIAG_CORE are each read by one function. */
static Diagnostic *group_reader(uint8_t group)
{
    switch (group) {
        case DIAG_SETTINGS:
            return read_settings;
        case DIAG_EMPTY_8:
        case DIAG_EMPTY_9:
            return read_empty_group;
        default:
            return NULL;
    }
}

static uint8_t read_diagnostics(const uint8_t *request, unsigned size, uint8_t *reply)
{
    uint8_t group = request_byte(request, size, REQUEST_GROUP);
    uint8_t op = request_byte(request, size, REQUEST_OP);
    uint8_t payload[MAX_REQUEST];
    memset(payload, 0, sizeof payload);
    payload[RESULT_GROUP] = group;
    payload[RESULT_OP] = op;

    uint8_t *out = payload + RESULT_HEADER;
    uint8_t written = 0;
    Diagnostic *read = group_reader(group);
    if (group == DIAG_CORE)
        payload[RESULT_STATUS] = core_request(op, request, size, out, &written);
    else if (read)
        payload[RESULT_STATUS] = read(op, request, size, out, RESULT_ROOM, &written);
    else
        payload[RESULT_STATUS] = DIAGNOSTIC_UNKNOWN;
    legacy_frame(reply, LEGACY_DIAGNOSTIC_REPLY, payload, RESULT_HEADER + written);
    return REPORT_SIZE;
}

static uint8_t read_system(const uint8_t *request, unsigned size, uint8_t *reply)
{
    SystemReply result = {.op = request_byte(request, size, SYSTEM_OP)};
    uint8_t length = SYSTEM_HEADER;

    switch (result.op) {
        case SYSTEM_ECHO:
            /* Echo up to two bytes, padding a short request with zeros. */
            result.echo[0] = request_byte(request, size, SYSTEM_ARGS);
            result.echo[1] = request_byte(request, size, SYSTEM_ARGS + 1);
            length += sizeof result.echo;
            break;
        case SYSTEM_VERSION:
            result.firmware.version = VERSION;
            result.firmware.build_length = BUILD_LENGTH;
            memcpy(result.firmware.build, firmware_build, BUILD_LENGTH);
            trace_log(trace_system_version, VERSION, firmware_build);
            length += sizeof result.firmware;
            break;
        case SYSTEM_TRACE_FLAGS:
            result.trace_flags = trace_flags();
            length += sizeof result.trace_flags;
            break;
        case SYSTEM_TRACE_SUPPRESSED:
            result.trace_suppressed = settings()->global.suppress_trace ? TRACE_SUPPRESSED : 0;
            length += sizeof result.trace_suppressed;
            break;
        default:
            result.status = DIAGNOSTIC_UNKNOWN;
            break;
    }
    legacy_frame(reply, LEGACY_SYSTEM, &result, length);
    return REPORT_SIZE;
}

static uint8_t unsupported_request(const uint8_t *request, unsigned size, uint8_t *reply)
{
    uint8_t payload[RESULT_HEADER];
    payload[RESULT_GROUP] = request_byte(request, size, REQUEST_GROUP);
    payload[RESULT_OP] = request_byte(request, size, REQUEST_OP);
    payload[RESULT_STATUS] = DIAGNOSTIC_UNKNOWN;
    legacy_frame(reply, LEGACY_UNSUPPORTED, payload, RESULT_HEADER);
    return REPORT_SIZE;
}

int handle_legacy(const uint8_t *request, unsigned size, uint8_t *reply, unsigned capacity)
{
    if (size < 4 || capacity < REPORT_SIZE)
        return 0;
    if (!has_sync(request))
        return 0;

    uint8_t cmd = request[2];
    switch (cmd) {
        case LEGACY_SYSTEM:
            return read_system(request, size, reply);
        case LEGACY_DIAGNOSTIC:
            return read_diagnostics(request, size, reply);
        case LEGACY_UNSUPPORTED:
            return unsupported_request(request, size, reply);
        case LEGACY_TEST_STREAM:
            return stream_request(request, size, reply);
        default: {
            uint8_t status = DIAGNOSTIC_UNKNOWN;
            legacy_frame(reply, cmd, &status, 1);
            return REPORT_SIZE;
        }
    }
}
