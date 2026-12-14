#ifndef F5_PROTOCOL_H
#define F5_PROTOCOL_H
#include <stddef.h>
#include "platform.h"

/* Names describe the observed wire format. The byte count passed to
 * byte_sum excludes both sync bytes and the checksum at the end. */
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
    CMD_SPECIAL = 0x12,
    CMD_OUTPUT_STATE = 0x53,
    CMD_OUTPUT_TIMED = 0x57,
    CMD_OUTPUT = 0xba,
    CMD_VERSION = 0xe0,
    CMD_INPUT = 0xee,
    CMD_EF = 0xef,
    CMD_MODE = 0xf3,
    CMD_CHANNEL_STATS = 0xf8,
    CMD_REPORT_STATS = 0xfa,
    CMD_PACKET_COUNTS = 0xfb,
    INPUT_XINPUT = 1,
    INPUT_FORGET_PEER = 4,
    INPUT_AXIS_MODE = 6,
    INPUT_FULL = 16,
    INPUT_USB_PULLUP = 32,
    INPUT_LINK_STATUS = 0xf0,
    GROUP_GAMEPAD = 1,
    GROUP_DESKTOP = 0x1e
};

enum { TONE_EXIT, TONE_SET, TONE_STOP, TONE_QUERY };
enum { MODE_USB = 0, MODE_RADIO = 1, MODE_EMI = 2 };

enum { PATH_DIRECT_USB = 1, PATH_USB_IRQ = 2, PATH_GPIO = 3, PATH_STARTUP = 4 };

/* Constants for the EE/F0 link report sent over UART. */
enum { TRANSPORT_USB = 1, TRANSPORT_RADIO = 2 };
enum { PEER_UNSYNCED, PEER_SYNCED, PEER_UNAVAILABLE };

enum { LINK_PAIRING = 2, LINK_PAIRED = 3 };
enum { RF_KIND_PAIR = 1, RF_KIND_DATA = 2 };
enum { DEFAULT_PAIR_ID = 0x39517695, PAIR_ACCESS_TAG = 0x71, DATA_ACCESS_TAG = 0x77 };

/* Each side fills its own two little-endian counters in a 0xfb report. */
enum { COUNT_PAD_TX = 5, COUNT_RECEIVER_RX = 7, COUNT_PAD_RX = 9, COUNT_RECEIVER_TX = 11 };

enum { HOP_ACK = 0xab, HOP_SYNC_BYTE = 0xf0, HOP_TOGGLE_BIT = 0x80 };

/* Channel changes take effect after the receiver acknowledges the request. */
enum {
    HOP_IDLE = 0,
    HOP_MONITOR = 1,
    HOP_REQUEST = 2,
    HOP_COOLDOWN = 3,
    HOP_START_DELAY = 16,
    HOP_SYNC = 17
};

enum { COUNTS_OFF = 0, COUNTS_RUNNING = 1, COUNTS_SEND_RESET = 2, COUNTS_RESTART = 3 };

enum { TX_IDLE = 0, TX_SENDING = 1, TX_WAIT_REPLY = 3, TX_RECEIVED = 4, TX_TIMEOUT = 5 };

enum { CHANNEL_COUNT = 10, SCAN_COUNT = 15, SCORE_ROUNDS = 2, MISS_THRESHOLD = 160 };

/* Slots 0, 3 and 6 never participate in channel rotation. */
#define IS_FIXED_HOP(i) ((i) == 0 || (i) == 3 || (i) == 6)

enum { RF_VERSION_LO = 0x48, RF_VERSION_HI = 0x10 };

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

/* EE byte 3 selects the payload format. EF uses the same frame size. */
typedef union {
    u8 bytes[REPORT_SIZE];
    struct {
        u8 sync[2], command;
        union {
            u8 payload[sizeof(FullInput)];
            FullInput input;
            /* The XInput motor bytes keep their offsets in a 0xBA report. */
            struct {
                u8 low_frequency, high_frequency;
            } rumble;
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
STATIC_ASSERT(link_status_layout,
              offsetof(Report, link.transport) == 4 && offsetof(Report, link.version_hi) == 7);
STATIC_ASSERT(rumble_layout, offsetof(Report, rumble.low_frequency) == 3 &&
                                 offsetof(Report, rumble.high_frequency) == 4);

u8 byte_sum(const u8 *p, unsigned n);

static inline u8 report_checksum(const u8 *report)
{
    return byte_sum(report + offsetof(Report, command), REPORT_SUM_BYTES);
}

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

/* UART staging area. The wire packet occupies bytes 1 through 32. */
typedef struct {
    u8 prefix;
    Report report;
    u8 tail[3];
} InputFrame;
STATIC_ASSERT(input_frame, sizeof(InputFrame) == 36);
typedef union {
    InputFrame frame;
    u8 bytes[sizeof(InputFrame)];
} ReportBuffer;
extern ReportBuffer report_buffer;

/* UART DMA uses a 4-byte length followed by a 128-byte buffer. */
typedef struct _attribute_aligned_(4) {
    u32 n;
    u8 payload[128];
} UartReport;

STATIC_ASSERT(uart_size, sizeof(UartReport) == 132);
typedef void (*UsbCallback)(u8, u32, u16);

#endif
