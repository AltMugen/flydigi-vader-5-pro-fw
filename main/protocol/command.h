#ifndef MAIN_COMMAND_H
#define MAIN_COMMAND_H

#include "base/wire.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Requests from the host. The radio chip passes them on and names the ones it
 * reads itself the same way in telink/common/protocol.h. */
enum {
    CMD_DEVICE_INFO = 0x01,
    CMD_STICK_OPTIONS_INFO = 0x03, /* restored 7.1 hardware option flags */
    CMD_SERIAL = 0x04,
    CMD_PROTOCOL_VERSIONS = 0x07,
    CMD_PRODUCT = 0x0f,
    CMD_GET_CONTROL = 0x10, /* whether a third-party program drives the outputs */
    CMD_DINPUT_REPORTS = 0x11,
    CMD_VIBRATION = 0x12,
    CMD_STICK_OPTIONS = 0x13, /* restored 7.1 hardware option selectors */
    CMD_SET_CONTROL = 0x1c,
    CMD_REBOOT = 0x1d,
    CMD_POWER_OFF = 0x1e,
    CMD_SERVICE = 0x1f, /* update modes, see request_service() */
    CMD_KEY_EVENTS = 0x20,
    CMD_NOTICE = 0x21, /* sent unasked: a line of text for the host */
    /* The diagnostic commands, which diagnostic_commands.h names one by one. A request in
     * this range goes to handle_legacy() and not to the command table. */
    CMD_LEGACY_FIRST = 0x30,
    CMD_TRANSFER_CHUNK = 0x39, /* sent unasked: one piece of a large reply */
    CMD_LEGACY_LAST = 0x3d,
    CMD_SNAPSHOT = 0x3e, /* sent unasked: a subscribed snapshot that changed */
    CMD_HAPTIC_MODE = 0x53,
    CMD_HAPTIC_STREAM = 0x57,
    CMD_OPTIONS = 0xa0,
    /* The profile commands, which profiles.c answers. */
    PROFILE_LIST = 0xa1,
    PROFILE_SELECT = 0xa2,
    PROFILE_READ = 0xa3,
    PROFILE_WRITE = 0xa4,
    PROFILE_SAVE = 0xa7,
    PROFILE_RESET = 0xaf,
    CMD_XINPUT_RUMBLE = 0xba, /* the radio chip's wrapping of an XInput motor report */
    CMD_IGNORED = 0xd0, /* dropped without a reply; see "Not understood yet" in docs/protocol.md */
    CMD_FACTORY = 0xfa,
    CMD_MODEL = 0xfe
};

/* The commands output_command() takes. They are numbered apart from the
 * host's commands above, and some numbers mean something else there. */
typedef enum {
    RADIO_CMD_VERSION = 0,
    RADIO_CMD_LINK_FLAGS = 4,
    RADIO_CMD_MODE = 0x31, /* a connection mode, or 0 to start pairing */
    RADIO_CMD_SLOT = 0x32,
    RADIO_CMD_SLEEP_MINUTES = 0x33,
    RADIO_CMD_GRIP_LEVEL = 0x34,
    RADIO_CMD_TRIGGER_TYPE = 0x35,
    RADIO_CMD_RESET = 0x3f
} RadioCommand;

/* The first payload byte of CMD_OPTIONS: which global setting to change. */
typedef enum {
    OPTION_NAME = 0x01,
    OPTION_QUICK_SWITCH = 0x14,
    OPTION_LOCAL_MAPPING = 0x17,
    OPTION_AUTO_CENTER = 0x19,
    OPTION_SLEEP_MINUTES = 0x20,
    OPTION_REPORT_HZ = 0x21,
    OPTION_STICK_BITS = 0x22,
    OPTION_THIRD_PARTY = 0x25,
    OPTION_XINPUT_HOME = 0x26
} OptionKey;

/* The status a reply carries. Zero marks success and makes room for a
 * payload; the others go out in its place. */
typedef enum {
    REPLY_OK,
    REPLY_BAD_VALUE,  /* a field is out of range, or the request was turned down */
    REPLY_BAD_LENGTH, /* the payload is too short or of the wrong size */
    REPLY_UNKNOWN,    /* no such operation */
    REPLY_FAILED,     /* the operation ran and did not succeed */
    REPLY_UNAVAILABLE /* not in this state, or another request is still running */
} ReplyStatus;

/* The status a diagnostic reply carries. Zero comes with the result; the
 * others go out in its place. */
typedef enum {
    DIAGNOSTIC_OK = 0,
    DIAGNOSTIC_INVALID = 0xfd,  /* malformed arguments */
    DIAGNOSTIC_UNKNOWN = 0xfe,  /* no such group or operation */
    DIAGNOSTIC_NOT_READY = 0xff /* nothing to answer with yet */
} DiagnosticStatus;

/* A frame from the host. */
typedef struct __attribute__((packed)) {
    uint8_t sync[2], command;
    uint8_t length; /* the payload's, and two more for this byte and the command */
    uint8_t payload[MAX_REQUEST];
    uint8_t checksum;
} RequestFrame;

/* The answer to one from the command table. */
typedef struct __attribute__((packed)) {
    uint8_t sync[2], command;
    uint8_t success; /* 1 when a payload follows, 0 when a status does */
    uint8_t unused;
    union {
        uint8_t payload[MAX_REPLY];
        uint8_t status; /* a ReplyStatus other than REPLY_OK */
    };
    uint8_t checksum;
} ReplyFrame;

_Static_assert(sizeof(RequestFrame) == REPORT_SIZE && sizeof(ReplyFrame) == REPORT_SIZE,
               "command frames");
_Static_assert(offsetof(RequestFrame, payload) == 4 && offsetof(ReplyFrame, payload) == 5,
               "command payloads");

/* Whether frame is a well-formed request. If it is, the three outputs are
 * set; if not, they are left alone. */
bool parse_request(const uint8_t *frame, uint8_t *command, const uint8_t **payload,
                   uint8_t *payload_size);

int dispatch_command(const uint8_t *request, uint8_t *reply);
void build_reply(uint8_t command, uint8_t status, const void *payload, uint8_t size,
                 uint8_t *reply);
/* What a handler returns to answer: both fill the reply and give its length.
 * reply_status() sends a status alone, reply_data() success and a payload. */
int reply_status(uint8_t command, ReplyStatus status, uint8_t *reply);
int reply_data(uint8_t command, const void *payload, uint8_t size, uint8_t *reply);

#endif
