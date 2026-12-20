#ifndef MAIN_USB_CONTROL_H
#define MAIN_USB_CONTROL_H

#include <stdint.h>

/* Control transfers use copy(0) to obtain the response length. */
typedef uint8_t *(*UsbCopy)(uint16_t size);
typedef void (*UsbCallback)(void);

typedef enum { USB_OK, USB_ERROR_REQUEST, USB_UNSUPPORTED, USB_NOT_READY } UsbResult;

enum {
    USB_GET_STATUS,
    USB_CLEAR_FEATURE,
    USB_SET_FEATURE = 3,
    USB_SET_ADDRESS = 5,
    USB_GET_DESCRIPTOR,
    USB_SET_DESCRIPTOR,
    USB_GET_CONFIGURATION,
    USB_SET_CONFIGURATION,
    USB_GET_INTERFACE,
    USB_SET_INTERFACE
};

enum {
    USB_DEVICE = 0,
    USB_INTERFACE = 1,
    USB_ENDPOINT = 2,
    USB_CLASS = 0x20,
    USB_IN = 0x80,
    USB_REMOTE_WAKEUP = 0x20,
    USB_SELF_POWERED = 0x40
};

enum {
    CONTROL_WAIT,
    CONTROL_SETTING_UP,
    CONTROL_IN,
    CONTROL_OUT,
    CONTROL_LAST_IN,
    CONTROL_LAST_OUT,
    CONTROL_STATUS_IN,
    CONTROL_STATUS_OUT,
    CONTROL_STALLED,
    CONTROL_PAUSED
};

/* wValue and wIndex are stored byte-swapped by the SETUP handler. */
typedef union {
    uint16_t word;
    struct {
        uint8_t high, low;
    };
} UsbParameter;

typedef struct {
    uint16_t remaining;
    uint16_t offset;
    uint16_t packet_size;
    UsbCopy copy;
} UsbTransfer;

typedef struct {
    uint8_t request_type, request;
    UsbParameter value, index;
    uint16_t length;
    uint8_t state, features, configuration, interface, alternate;
    UsbTransfer transfer;
} UsbDevice;

typedef struct {
    UsbCallback get_configuration;
    UsbCallback set_configuration;
    UsbCallback get_interface;
    UsbCallback set_interface;
    UsbCallback get_status;
    UsbCallback clear_feature;
    UsbCallback set_endpoint_feature;
    UsbCallback set_device_feature;
    UsbCallback set_address;
} UsbRequests;

typedef struct {
    UsbCallback init, reset, status_in, status_out;
    UsbResult (*data_setup)(uint8_t request);
    UsbResult (*no_data_setup)(uint8_t request);
    UsbResult (*check_interface)(uint8_t interface, uint8_t alternate);
    UsbCopy device, config, string;
    uint8_t *receive_buffer;
    uint8_t packet_size;
} UsbProperties;

typedef struct {
    uint8_t endpoints, configurations;
} UsbLimits;

typedef struct {
    const uint8_t *data;
    uint16_t size;
} UsbDescriptor;

extern UsbDevice *usb_device;
extern UsbProperties *usb_properties;
extern UsbRequests *usb_requests;
extern UsbRequests hid_requests;
extern UsbProperties hid_properties;
extern UsbLimits usb_limits;
extern UsbCallback usb_in_handlers[7], usb_out_handlers[7];
extern uint16_t usb_interrupt_mask;
extern volatile uint16_t ep0_tx, ep0_rx;
extern volatile uint16_t usb_irq;
extern volatile uint8_t usb_frames;

extern uint8_t usb_need_zero;

/* Whom the request in progress addresses. The type bits stay in the value, so
 * a class or a vendor request never compares equal to a plain USB_DEVICE,
 * USB_INTERFACE or USB_ENDPOINT. */
static inline uint8_t recipient(void)
{
    return usb_device->request_type & ~USB_IN;
}

uint8_t *usb_get_configuration(uint16_t size);
uint8_t *usb_get_interface(uint16_t size);
uint8_t *usb_get_status(uint16_t size);
void usb_send_control(void);
UsbResult usb_set_configuration(void);
UsbResult usb_set_interface(void);
UsbResult usb_clear_feature(void);
UsbResult usb_set_endpoint_feature(void);
uint8_t usb_control_setup(void);
uint8_t usb_control_in(void);
uint8_t usb_control_out(void);
uint8_t *usb_descriptor(uint16_t size, const UsbDescriptor *descriptor);
void usb_address(uint8_t address);
void usb_noop(void);
void usb_init(void);
void usb_transfer_irq(void);

#endif
