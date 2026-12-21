#ifndef MAIN_USB_CONTROL_H
#define MAIN_USB_CONTROL_H

#include <stdbool.h>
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

/* Where the control transfer on endpoint 0 stands. */
typedef enum {
    CONTROL_WAIT,
    CONTROL_SETTING_UP, /* a SETUP packet is being decoded */
    CONTROL_IN,         /* sending data, more packets follow */
    CONTROL_OUT,        /* receiving data, a full packet or more left */
    CONTROL_LAST_IN,    /* the last data packet to the host is armed */
    CONTROL_LAST_OUT,   /* receiving data, less than a packet left */
    CONTROL_STATUS_IN,  /* the zero-length packet that ends a request is armed */
    CONTROL_STATUS_OUT, /* waiting for the host to acknowledge the data sent */
    CONTROL_STALLED,    /* the request was refused; both directions stall */
    CONTROL_PAUSED      /* the class driver deferred the request */
} ControlState;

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
    ControlState state;
    uint8_t features, configuration, interface, alternate;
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
    UsbCallback init, reset;
    /* A new request has arrived. Whatever came before it is over, whether it
     * was finished or not. */
    UsbCallback setup;
    UsbCallback status_in, status_out;
    /* The last data packet of a request from the host has arrived. Returns
     * whether the data are ones that the request can carry; if not, the
     * status stage stalls and status_in() does not run. */
    bool (*data_received)(void);
    UsbResult (*data_setup)(uint8_t request);
    UsbResult (*no_data_setup)(uint8_t request);
    UsbResult (*check_interface)(uint8_t interface, uint8_t alternate);
    UsbCopy device, config, string;
    uint8_t packet_size;
} UsbProperties;

typedef struct {
    uint8_t endpoints, configurations;
} UsbLimits;

typedef struct {
    const uint8_t *data;
    uint16_t size;
} UsbDescriptor;

/* The state of endpoint 0. control.c keeps the one instance; the type is here
 * for tests/layout. */
typedef struct {
    /* The request in progress and what the host has set. The handling of each
     * packet on endpoint 0 and the class driver change it. */
    UsbDevice device;
    /* The STAT fields that endpoint 0 gets once its packet is handled.
     * usb_control_packet() reads them from the register, and what handles the
     * packet changes them. */
    uint16_t ep0_tx, ep0_rx;
    /* Set when a response is shorter than the host asked for and ends on a
     * packet boundary. Only a zero-length packet tells the host that it is
     * complete. */
    bool need_zero;
} UsbControl;

/* The request in progress and what the host has set. */
const UsbDevice *usb_device(void);

/* Whom the request in progress addresses. The type bits stay in the value, so
 * a class or a vendor request never compares equal to a plain USB_DEVICE,
 * USB_INTERFACE or USB_ENDPOINT. */
static inline uint8_t recipient(void)
{
    return usb_device()->request_type & ~USB_IN;
}

/* Changes to the device that the standard requests and the class driver make.
 * usb_start_copy() makes copy the routine that supplies or takes the data of
 * the request, from offset 0, and calls copy(0), which gives the length
 * through usb_set_length(). A routine that gives none has nothing to send, and
 * the request stalls. */
void usb_start_copy(UsbCopy copy);
void usb_set_length(uint16_t length);
void usb_configure(uint8_t configuration);
void usb_select_interface(uint8_t interface, uint8_t alternate);
void usb_set_features(uint8_t features);

void usb_send_control(void);
/* Each handles one packet on endpoint 0 and says whether the class driver
 * deferred the request. */
bool usb_control_setup(void);
bool usb_control_in(void);
bool usb_control_out(void);
/* Handles the packet that completed on endpoint 0, out or in. Returns false
 * when an OUT packet is expected but the endpoint does not report one; both
 * directions then stay at NAK. */
bool usb_control_packet(bool out);
void usb_address(uint8_t address);
void usb_noop(void);
void usb_init(void);

#endif
