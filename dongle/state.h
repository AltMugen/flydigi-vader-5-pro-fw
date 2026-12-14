#ifndef F5_STATE_H
#define F5_STATE_H

#include "protocol.h"
#include "queue.h"
#include "desktop.h"

/* Boot marker in the first vendor update block. */
typedef union {
    u8 bytes[BLOCK_DATA_BYTES];
    struct {
        u8 prefix[8];
        u32 marker;
    };
} FirstBlock;

typedef struct {
    u32 image_crc, signature;
} DeviceInfo;
STATIC_ASSERT(device_info_size, sizeof(DeviceInfo) == 8);

extern DeviceInfo device_info;
extern VendorFrame ep0_report_buffer;
extern FirstBlock update_first_block _attribute_aligned_(4);
extern u16 vendor_offset, usb_rx_length;
extern u32 vendor_send_time, session_tick;
extern u8 usb_ota_running, update_enabled, ota_failure;
extern u16 ota_index, ota_word;
extern u32 image_slot, image_file_size, ota_offset;

enum { TONE_IDLE, TONE_START, TONE_RUNNING, TONE_RESTART };
extern int power_ctrl_state;
extern volatile u32 tx_power_timer;
extern u16 rx_bad_checksums;

extern Desktop desktop_held, desktop_reported;
extern FullInput desktop_input _attribute_aligned_(4);
extern u32 last_desktop_tick;
extern u8 desktop_dirty_mask, next_desktop;
extern s8 wheel;
extern u8 default_input_mode, axis_mode, last_report_length;
extern Command command_storage[COMMAND_SLOTS], reply_storage[COMMAND_SLOTS];
extern u8 usb_tx_pool[4][80], hid_info[4];

#endif
