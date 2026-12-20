#include "usb/reports.h"
#include "usb/descriptors.h"
#include "usb/features.h"
#include "usb/hid.h"
#include "usb/standard.h"
#include <stddef.h>

uint8_t hid_report_buffer[128];
uint8_t hid_pending_request;

uint8_t *hid_get_device(uint16_t size)
{
    return usb_descriptor(size, &hid_device);
}

uint8_t *hid_get_config(uint16_t size)
{
    return usb_descriptor(size, &hid_config);
}

uint8_t *hid_get_string(uint16_t size)
{
    uint8_t index = usb_device->value.low;
    if (index > 4)
        return NULL;
    return usb_descriptor(size, &hid_strings[index]);
}

uint8_t *hid_get_report_descriptor(uint16_t size)
{
    return usb_descriptor(size, &hid_report);
}

uint8_t *hid_get_descriptor(uint16_t size)
{
    return usb_descriptor(size, &hid_strings[4]);
}

void hid_status_in(void)
{
    if (hid_pending_request == SET_REPORT) {
        hid_pending_request = 0;
        const FeatureReport *report = feature_report(hid_report_buffer[0]);
        if (report)
            hid_features[report->set](hid_report_buffer + 1);
    }
}

/* A report travels through hid_report_buffer in either direction, and its
 * length is the one the host asked for. */
static uint8_t *report_data(uint16_t size)
{
    if (!size) {
        usb_device->transfer.remaining = usb_device->length;
        return NULL;
    }
    return hid_report_buffer;
}

uint8_t *hid_set_report(uint16_t size)
{
    return report_data(size);
}

uint8_t *hid_get_report(uint16_t size)
{
    return report_data(size);
}
