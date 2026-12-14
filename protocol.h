#ifndef F5_PROTOCOL_H
#define F5_PROTOCOL_H
#include "platform.h"

/* Names describe the observed wire format. The byte count passed to
 * byte_sum excludes both sync bytes and the checksum at the end. */
enum {
    SYNC_FIRST = 0x5a,
    SYNC_SECOND = 0xa5,
    REPORT_SIZE = 32,
    REPORT_SUM_BYTES = REPORT_SIZE - 3,
    XINPUT_SIZE = 20,
    VENDOR_SIZE = 64,
    CMD_OUTPUT = 0xba,
    CMD_VERSION = 0xe0,
    CMD_INPUT = 0xee,
    CMD_EF = 0xef,
    CMD_MODE = 0xf3,
    CMD_CHANNEL_STATS = 0xf8,
    CMD_PACKET_COUNTS = 0xfb,
    INPUT_XINPUT = 1,
    INPUT_FORGET_PEER = 4,
    INPUT_AXIS_MODE = 6,
    INPUT_FULL = 16,
    INPUT_ANALOG_FLAG = 32,
    INPUT_LINK_STATUS = 0xf0,
    GROUP_GAMEPAD = 1,
    GROUP_DESKTOP = 0x1e
};

/* config is indexed by byte. desktop_active is a separate path selector. */
enum {
    CFG_MODE = 10,
    CFG_FORGET_PEER = 11,
    CFG_NOTIFY = 12,
    CFG_CHANNEL_STATS = 14,
    CFG_PACKET_COUNTS = 15
};

enum { MODE_USB = 0, MODE_RADIO = 1, MODE_EMI = 2 };

enum { PATH_DIRECT_USB = 1, PATH_USB_IRQ = 2, PATH_GPIO = 3 };

enum { LINK_PAIRING = 2, LINK_PAIRED = 3 };

enum { TX_IDLE = 0, TX_SENDING = 1, TX_WAIT_REPLY = 3, TX_RECEIVED = 4, TX_TIMEOUT = 5 };

enum { CHANNEL_COUNT = 10, SCAN_COUNT = 15, SCORE_ROUNDS = 2, MISS_THRESHOLD = 160 };

enum { RF_VERSION_LO = 0x48, RF_VERSION_HI = 0x10 };

enum { EP_CONTROL_SIZE = 8, EP_XINPUT = 1, EP_DESKTOP = 2, EP_OTHER = 3, EP_VENDOR = 4 };

/* UART staging area. The wire packet occupies bytes 1 through 32. */
typedef struct {
    u8 prefix;
    u8 data[REPORT_SIZE];
    u8 tail[3];
} InputFrame;
typedef char check_input_frame[sizeof(InputFrame) == 36 ? 1 : -1];
typedef union {
    InputFrame frame;
    u8 bytes[sizeof(InputFrame)];
} ReportBuffer;
extern ReportBuffer report_buffer;

/* First 36 bytes shared by the UART parser and DMA path. */
typedef struct __attribute__((aligned(4))) {
    u32 n;
    u8 payload[REPORT_SIZE];
} UartReport;

typedef char check_uart_size[sizeof(UartReport) == 36 ? 1 : -1];
extern UartReport uart_in, uart_out;
typedef void (*UsbCallback)(u8, u32, u16);
extern UsbCallback callback_slot;

/* The RF chip reads 20 bytes from the factory settings page. */
typedef union __attribute__((packed)) {
    u8 bytes[20];
    u32 id;
} TxSettings;

extern TxSettings tx_settings;

enum { SETTING_TX_POWER = 9, SETTING_PAIR_POWER = 10, SETTING_CAP = 13 };

/* Link setup stores its parameters inside the initialized defaults area. */
typedef struct __attribute__((aligned(4))) {
    u8 *buf;
    u32 flags;
} LinkParams;
extern const LinkParams params;

#endif
