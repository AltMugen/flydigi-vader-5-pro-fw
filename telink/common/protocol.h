#ifndef F5_PROTOCOL_H
#define F5_PROTOCOL_H
#include <stddef.h>
#include "platform.h"

/* Reports exchanged with the main MCU, the receiver and the USB host. The
 * command meanings come from the main MCU firmware 7.2.2.8; docs/protocol.md
 * has the details. The byte count passed to byte_sum excludes both sync bytes
 * and the checksum at the end. */
enum {
    SYNC_FIRST = 0x5a,
    SYNC_SECOND = 0xa5,
    REPORT_SIZE = 32,
    REPORT_SUM_BYTES = REPORT_SIZE - 3,
    XINPUT_SIZE = 20,
    XINPUT_OUTPUT_SIZE = 8,
    USB_KEY_COUNT = 6,
    VENDOR_SIZE = 64,
    VENDOR_REPORT_ID = 5,
    CMD_DEVICE_INFO = 0x01,
    CMD_VIBRATION = 0x12,     /* four motor strengths, no reply */
    CMD_HAPTIC_MODE = 0x53,   /* effect mode of a trigger or grip motor */
    CMD_HAPTIC_STREAM = 0x57, /* haptic samples played as they arrive */
    CMD_XINPUT_RUMBLE = 0xba, /* an XInput motor report wrapped in a frame */
    CMD_VERSION = 0xe0,
    CMD_INPUT = 0xee,
    CMD_DINPUT = 0xef,
    CMD_MODE = 0xf3,
    CMD_CHANNEL_STATS = 0xf8,
    CMD_CHANNEL_REPORT = 0xf9,
    CMD_REPORT_STATS = 0xfa,
    CMD_PACKET_COUNTS = 0xfb,
    /* Payload formats of CMD_INPUT. */
    INPUT_XINPUT = 1,
    INPUT_FORGET_PEER = 4, /* the main MCU asks for a new pairing */
    INPUT_STICK_BITS = 6,  /* stick resolution, see axes.c */
    INPUT_FULL = 16,
    INPUT_USB_PULLUP = 32,
    INPUT_LINK_STATUS = 0xf0,
    GROUP_GAMEPAD = 1,
    GROUP_DESKTOP = 0x1e
};

typedef struct {
    u8 sync[2], command, length;
    u8 operation, power, channel;
} ModeRequest;

/* F3 uses a short checksum and pads the rest of the USB report with zeros. */
typedef struct {
    u8 sync[2], command, length;
    u8 accepted, enabled, power, channel, checksum;
    u8 reserved[REPORT_SIZE - 9];
} ModeReply;
STATIC_ASSERT(mode_reply_size,
              sizeof(ModeReply) == REPORT_SIZE && offsetof(ModeReply, checksum) == 8);

enum { TONE_EXIT, TONE_SET, TONE_STOP, TONE_QUERY };
enum { RF_KIND_MASK = 0x0f, RF_FLAGS_MASK = 0xf0, RF_FAST_FRAME = 0x80 };
enum { RF_KIND_PAIR = 1, RF_KIND_DATA = 2, RF_TRAILER_SIZE = 2, RF_SYNC = 0xaa };

/* The receiver returns its access ID and echoes the controller token.
 * Both sides count the radio_length byte itself for pairing frames. */
typedef struct {
    u32 dma_length;
    u8 radio_length, kind;
    u32 receiver_id;
    u32 controller_token;
} PairPacket;
STATIC_ASSERT(pair_size, sizeof(PairPacket) == 14);
STATIC_ASSERT(pair_receiver, offsetof(PairPacket, receiver_id) == 6);
STATIC_ASSERT(pair_token, offsetof(PairPacket, controller_token) == 10);
enum {
    PAIR_RADIO_LENGTH = sizeof(PairPacket) - offsetof(PairPacket, radio_length),
    PAIR_DMA_LENGTH = PAIR_RADIO_LENGTH + 1
};

enum { DEFAULT_PAIR_ID = 0x39517695, PAIR_ACCESS_TAG = 0x71, DATA_ACCESS_TAG = 0x77 };

enum { HOP_ACK = 0xab, HOP_SYNC_BYTE = 0xf0, HOP_TOGGLE_BIT = 0x80 };

typedef enum {
    TX_IDLE = 0,
    TX_SENDING = 1,
    TX_WAIT_REPLY = 3,
    TX_RECEIVED = 4,
    TX_TIMEOUT = 5
} TxPhase;
STATIC_ASSERT(tx_phase_size, sizeof(TxPhase) == 1);

typedef struct {
    u16 sent, received;
} PacketCounts;
STATIC_ASSERT(packet_counts_size, sizeof(PacketCounts) == 4);

enum { CHANNEL_COUNT = 10, SCAN_COUNT = 15, SCORE_ROUNDS = 2, MISS_THRESHOLD = 160 };

enum {
    EP_CONTROL_SIZE = 8,
    EP_XINPUT = 1,
    EP_DESKTOP = 2,
    EP_CONTROLLER = 3,
    EP_VENDOR = 4,
    EP_XINPUT_OUT = 5,
    EP_CONTROLLER_OUT = 6
};

/* The EE group bits differ from the report IDs on the desktop interface. */
enum { MOUSE = 2, KEYBOARD = 4, CONSUMER = 8, SYSTEM = 16 };
enum { KEYBOARD_ID = 1, MOUSE_ID = 3, CONSUMER_ID = 4, SYSTEM_ID = 5 };

typedef union {
    u16 bits;
    struct {
        u8 low, high;
    };
} SystemKeys;

typedef struct {
    u8 type, groups;
    u16 buttons, extra;
    u8 lt, rt;
    u16 lx, ly, rx, ry;
    u8 mouse;
    s16 dx, dy;
    u8 mods, key[3], consumer;
    SystemKeys system;
} FullInput;

STATIC_ASSERT(desktop_offsets, offsetof(FullInput, system) == 26);
STATIC_ASSERT(full_input_size, sizeof(FullInput) == 28);

typedef struct {
    u8 id, len, buttons_lo, buttons_hi, lt, rt;
    u16 axes[4];
    u8 tail[6];
} XReport;

STATIC_ASSERT(axis_offset, offsetof(XReport, axes) == 6);
STATIC_ASSERT(xinput_report_size, sizeof(XReport) == XINPUT_SIZE);

static inline XReport xinput_report(const FullInput *input)
{
    return (XReport){
        .len = XINPUT_SIZE,
        .buttons_lo = input->buttons,
        .buttons_hi = input->buttons >> 8,
        .lt = input->lt,
        .rt = input->rt,
        .axes = {input->lx, input->ly, input->rx, input->ry},
    };
}

/* Short CMD_VIBRATION (V2), or the prefix of its padded USB report.
 * The length includes two bytes beyond the four motor levels. */
typedef struct {
    u8 left, right, lt, rt;
} VibrationLevels;
typedef struct {
    u8 sync[2], command, length;
    VibrationLevels levels;
} VibrationRequest;
STATIC_ASSERT(vibration_request_size, sizeof(VibrationRequest) == 8);
static inline int claims_v2(const VibrationRequest *request, unsigned size)
{
    return size >= offsetof(VibrationRequest, levels) && request->command == CMD_VIBRATION &&
           request->length == sizeof(VibrationLevels) + 2;
}
static inline int is_v2(const VibrationRequest *request, unsigned size)
{
    return size >= sizeof(*request) && claims_v2(request, size);
}
static inline int vibration_nonzero(VibrationLevels levels)
{
    return levels.left || levels.right || levels.lt || levels.rt;
}

/* XInput places the two motor strengths at the same offsets as CMD_XINPUT_RUMBLE. */
typedef struct {
    u8 id, length, reserved, low_frequency, high_frequency, extra[3];
} XOutput;
STATIC_ASSERT(xoutput_size, sizeof(XOutput) == XINPUT_OUTPUT_SIZE &&
                                offsetof(XOutput, low_frequency) == 3 &&
                                offsetof(XOutput, high_frequency) == 4);

/* Repeat every 50 ms while running and twice after both motors stop. */
enum { REPEAT_TICK_MS = 10, REPEAT_TICKS = 5, STOP_REPEATS = 2, REPEAT_CONTINUOUS = 0xff };

/* Byte 3 of CMD_INPUT selects the payload format. CMD_DINPUT has the same
 * frame size and carries sticks, buttons, triggers, gyro and accelerometer. */
typedef union {
    u8 bytes[REPORT_SIZE];
    VibrationRequest vibration;
    struct {
        u8 sync[2], command;
        union {
            u8 payload[sizeof(FullInput)];
            FullInput input;
            struct {
                u8 type;
                XReport pad;
            } short_input;
            struct {
                u8 prefix[14], receiver_hi, receiver_lo;
            } device_info;
            /* The XInput motor bytes keep their offsets in CMD_XINPUT_RUMBLE. */
            struct {
                u8 low_frequency, high_frequency;
            } rumble;
            /* Haptic commands. The length counts the payload plus two.
             * Only CMD_HAPTIC_MODE has the area, channel and mode bytes. */
            struct {
                u8 length, area, channel, mode;
            } output;
            struct {
                u8 type, value;
            };
            struct {
                u8 type, transport, peer, version_lo, version_hi;
            } link;
        };
        u8 checksum;
    };
} Report;
STATIC_ASSERT(radio_report_size, sizeof(Report) == REPORT_SIZE);

STATIC_ASSERT(short_input_offset, offsetof(Report, short_input.pad) == 4);
STATIC_ASSERT(device_info_version, offsetof(Report, device_info.receiver_hi) == 17);
STATIC_ASSERT(link_status_layout,
              offsetof(Report, link.transport) == 4 && offsetof(Report, link.version_hi) == 7);
STATIC_ASSERT(output_layout,
              offsetof(Report, output.length) == 3 && offsetof(Report, output.mode) == 6);
STATIC_ASSERT(rumble_layout,
              offsetof(Report, rumble.low_frequency) == offsetof(XOutput, low_frequency) &&
                  offsetof(Report, rumble.high_frequency) == offsetof(XOutput, high_frequency));

u8 byte_sum(const u8 *p, unsigned n);

static inline u8 report_checksum(const u8 *report)
{
    return byte_sum(report + offsetof(Report, command), REPORT_SUM_BYTES);
}

/* Both E0 replies carry a device ID and two version bytes.
 * The checksum covers the seven bytes from command through version_hi. */
enum { VERSION_CONTROLLER = 1, VERSION_RECEIVER = 2 };

typedef struct {
    u8 sync[2], command, type, reserved0, device, reserved1;
    u8 version_lo, version_hi, checksum;
    u8 padding[REPORT_SIZE - 10];
} VersionReply;
STATIC_ASSERT(version_layout,
              sizeof(VersionReply) == REPORT_SIZE && offsetof(VersionReply, checksum) == 9);

static inline void fill_version_reply(VersionReply *reply, u8 device, u8 lo, u8 hi)
{
    reply->sync[0] = SYNC_FIRST;
    reply->sync[1] = SYNC_SECOND;
    reply->command = CMD_VERSION;
    reply->type = 1;
    reply->device = device;
    reply->version_lo = lo;
    reply->version_hi = hi;
    const u8 *data = (const u8 *)reply;
    enum { FIRST = offsetof(VersionReply, command), CHECKSUM = offsetof(VersionReply, checksum) };
    reply->checksum = byte_sum(data + FIRST, CHECKSUM - FIRST);
}

/* radio_length counts kind and the body. A data frame ends with two bytes
 * after the report, or directly after RF_SYNC during synchronization.
 * The controller echoes the receiver sequence in the penultimate byte. */
typedef struct {
    u32 dma_length;
    u8 radio_length, kind;
    union {
        u8 body[REPORT_SIZE + RF_TRAILER_SIZE];
        struct {
            Report report;
            u8 sequence, hop_status;
        };
    };
} Packet;

STATIC_ASSERT(packet_size, sizeof(Packet) == 40);
STATIC_ASSERT(packet_sequence, offsetof(Packet, sequence) == 38);
STATIC_ASSERT(packet_hop_status, offsetof(Packet, hop_status) == 39);

/* A 64-byte vendor report can carry up to three update blocks. */
enum { BLOCK_DATA_BYTES = 16, BLOCK_CRC_OFFSET = 18, BLOCK_WIRE_BYTES = 20 };

typedef struct {
    u16 index;
    u8 bytes[BLOCK_DATA_BYTES];
    u16 crc;
} UpdateBlock;

typedef union {
    u8 raw[VENDOR_SIZE];
    struct {
        u8 id, command;
        u16 length;
        union {
            u8 bytes[VENDOR_SIZE - 4];
            UpdateBlock blocks[(VENDOR_SIZE - 4) / BLOCK_WIRE_BYTES];
        };
    };
} VendorFrame;

STATIC_ASSERT(block_layout, sizeof(UpdateBlock) == BLOCK_WIRE_BYTES &&
                                offsetof(UpdateBlock, crc) == BLOCK_CRC_OFFSET);
STATIC_ASSERT(vendor_frame_size, sizeof(VendorFrame) == VENDOR_SIZE);

typedef void (*UsbCallback)(u8, u32, u16);

#endif
