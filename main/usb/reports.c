#include "usb/reports.h"
#include "usb/descriptors.h"
#include "usb/features.h"
#include "usb/hid.h"
#include "usb/standard.h"
#include <stdbool.h>
#include <stddef.h>

/* A feature report in either direction: its ID, then its bytes. */
static uint8_t hid_report_buffer[128];
/* SET_REPORT while a report from the host waits for its status stage. */
static uint8_t hid_pending_request;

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
    uint8_t index = usb_device()->value.low;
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

/* A host that gives up in the middle of a report goes on with another request
 * or a bus reset. The status stage of what follows must not carry the report
 * out on the bytes that the buffer happens to hold. */
void hid_drop_report(void)
{
    hid_pending_request = 0;
}

/* The length was checked for the report that wValue names, and the first byte
 * of the data picks the handler. SET_REPORT is the only request with data
 * that a host sends. */
bool hid_check_report(void)
{
    return hid_report_buffer[0] == usb_device()->value.low;
}

void hid_status_in(void)
{
    if (hid_pending_request == SET_REPORT) {
        hid_pending_request = 0;
        const FeatureReport *report = feature_report(hid_report_buffer[0]);
        if (report)
            feature_run(report->set, hid_report_buffer + 1);
    }
}

/* A report travels through hid_report_buffer in either direction, and its
 * length is the one the host asked for. That can be more than one packet. */
static uint8_t *hid_report_data(uint16_t size)
{
    if (!size) {
        usb_set_length(usb_device()->length);
        return NULL;
    }
    return hid_report_buffer + usb_device()->transfer.offset;
}

/* No report is longer than the buffer. The control code reads a length of
 * 0xffff as a deferred request and then answers no further SETUP packet, so a
 * host could lock endpoint 0 with one request. */
UsbCopy hid_report_request(uint8_t request)
{
    const UsbDevice *device = usb_device();
    const FeatureReport *report = feature_report(device->value.low);
    if (!report || device->length > sizeof hid_report_buffer)
        return NULL;
    /* The direction of the data stage is the host's to say, and it has to be
     * the one that the request needs. */
    bool in = device->request_type & USB_IN;
    if (in != (request == GET_REPORT))
        return NULL;

    switch (request) {
        case GET_REPORT:
            if (report->get == NO_FEATURE)
                return NULL;
            feature_run(report->get, hid_report_buffer + 1);
            return hid_report_data;
        case SET_REPORT:
            /* A report shorter than its descriptor says would leave the
             * handler reading what the previous report left behind. */
            if (device->length <= report->size)
                return NULL;
            hid_pending_request = SET_REPORT;
            return hid_report_data;
        default:
            return NULL;
    }
}
