#include "transport.h"
#include "system/board.h"
#include "system/device.h"
#include "system/settings.h"
#include <string.h>

void reports_init(void)
{
    transport_init();
}

void report_start(void)
{
    transport_init();
}

void report_stop(void)
{
    transport_init();
}

void route_wired(void)
{
    set_usb_route(1);
}

void route_wireless(void)
{
    set_usb_route(0);
}

static void update_radio_version(void)
{
    uint8_t version[2];
    if (!take_link_event(version))
        return;

    DeviceInfo info;
    memcpy(&info, device_info(), sizeof(info));
    memcpy(info.radio_version, version, sizeof(version));
    update_record(UPDATE_DEVICE, &info, sizeof(info), 0);
}

void reports_update(uint16_t elapsed)
{
    update_radio_version();
    send_next_frame();
}
