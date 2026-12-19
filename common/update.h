#ifndef F5_UPDATE_H
#define F5_UPDATE_H
#include "protocol.h"
#include "queue.h"

/* The vendor info reply returns the signature first and the image CRC second. */
typedef struct {
    u32 image_crc, signature;
} DeviceInfo;
STATIC_ASSERT(device_info_size, sizeof(DeviceInfo) == 8);

extern DeviceInfo device_info;

void read_image_crc(void);
void reset_usb_queue(void);
void usb_callback(u8 data, u32 report_id, u16 length);
void service_vendor(void);
int update_running(void);
u16 crc16(const u8 *p, unsigned n);

#endif
