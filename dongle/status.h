#ifndef F5_STATUS_H
#define F5_STATUS_H
#include "platform.h"

typedef enum {
    USB_INITIAL,
    USB_ACTIVE,
    USB_POWER_DOWN_MDEV2,
    USB_DETACHED,
    USB_POWER_DOWN
} UsbStatus;
typedef enum { CHANNEL_INDEX = 1, CHANNEL_NUMBER = 2 } ChannelQuery;
enum { REPORT_STATS_RUNNING = 2 };
typedef enum { REPORT_STATS_RESET, REPORT_RECEIVED, REPORT_SENT, REPORT_BUSY } ReportEvent;
STATIC_ASSERT(status_enums, sizeof(UsbStatus) == 1 && sizeof(ReportEvent) == 1);

extern UsbStatus usb_enabled;
extern u16 rx_valid_total;
extern u16 report_count, sent_total, busy_count;
extern u32 report_time;

void init_io_receiver(void);
void check_usb(void);
void service_link(void);
void tick_link(void);
void timer_tick(void);
u8 channel_info(ChannelQuery item);
u8 get_rssi(void);
void count_report(ReportEvent event);

#endif
