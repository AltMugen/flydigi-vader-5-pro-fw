#ifndef F5_UPDATE_H
#define F5_UPDATE_H
#include "protocol.h"
#include "queue.h"

/* The first block contains the boot marker at byte 8. */
typedef union {
    u8 bytes[BLOCK_DATA_BYTES];
    struct {
        u8 prefix[8];
        u32 marker;
    };
} FirstBlock;

/* The vendor info reply returns the signature first and the image CRC second. */
typedef struct {
    u32 image_crc, signature;
} DeviceInfo;
STATIC_ASSERT(device_info_size, sizeof(DeviceInfo) == 8);

/* EP4 queues raw vendor frames, without a Command header. */
typedef u8 VendorTxPool[4][80];
extern VendorTxPool usb_tx_pool;
extern Queue usb_tx_queue;

extern DeviceInfo device_info;
extern VendorFrame usb_ep0_rx_buffer;
extern FirstBlock update_first_block _attribute_aligned_(4);
extern u16 vendor_offset, usb_rx_length;
extern u32 vendor_send_time, session_tick;
extern u8 usb_ota_running, update_enabled, ota_failure;
extern u16 update_transfer_index, ota_word;
extern u32 image_slot, image_file_size, ota_offset;

int read_image_crc(void);
void reset_usb_queue(void);
void usb_callback(u8 data, u32 report_id, u16 length);
void service_vendor(void);
u32 crc16(const u8 *p, int n);
u32 crc32_half_cal(u32 state, const u8 *p, const u32 *lookup, int n);

#endif
