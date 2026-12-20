#ifndef MAIN_USB_IO_H
#define MAIN_USB_IO_H

#include <stdbool.h>
#include <stdint.h>

/* Every 16-bit USB register occupies a 32-bit word on the peripheral bus. */
#define USB_REG(offset) (*(volatile uint32_t *)(0x40005c00u + (offset)))
#define USB_EP(ep)      USB_REG(4 * (int)(ep))
#define USB_CONTROL     USB_REG(0x40)
#define USB_STATUS      USB_REG(0x44)
#define USB_FRAME       USB_REG(0x48)
#define USB_ADDRESS     USB_REG(0x4c)
#define USB_TABLE       USB_REG(0x50)
#define USB_CONNECT     USB_REG(0x54)
#define USB_PMA         0x40006000u

enum {
    EP_ADDRESS = 0x000f,
    EP_TX_STATUS = 0x0030,
    EP_TX_STALL = 0x0010,
    EP_TX_NAK = 0x0020,
    EP_TX_VALID = 0x0030,
    EP_TX_TOGGLE = 0x0040,
    EP_TX_DONE = 0x0080,
    EP_KIND = 0x0100,
    EP_TYPE = 0x0600,
    EP_CONTROL = 0x0200,
    EP_SETUP = 0x0800,
    EP_RX_STATUS = 0x3000,
    EP_RX_STALL = 0x1000,
    EP_RX_NAK = 0x2000,
    EP_RX_VALID = 0x3000,
    EP_RX_TOGGLE = 0x4000,
    EP_RX_DONE = 0x8000,

    EP_ATTRIBUTES = EP_ADDRESS | EP_KIND | EP_TYPE | EP_SETUP,
    EP_DONE = EP_RX_DONE | EP_TX_DONE,
    EP_PRESERVE = EP_ATTRIBUTES | EP_DONE,
};

enum {
    USB_FORCE_RESET = 1,
    USB_LOW_POWER = 4,
    USB_FORCE_SUSPEND = 8,
    USB_RESUME = 0x10,
    USB_DIRECTION = 0x10,
    USB_ENABLED = 0x80,
    USB_ESOF = 0x0100,
    USB_SOF = 0x0200,
    USB_RESET = 0x0400,
    USB_SUSPEND = 0x0800,
    USB_WAKEUP = 0x1000,
    USB_ERROR = 0x2000,
    USB_TRANSFER = 0x8000,
    USB_IRQ_MASK = USB_TRANSFER | USB_ERROR | USB_WAKEUP | USB_SUSPEND | USB_RESET | USB_SOF |
        USB_ESOF
};

/* Packet memory holds a halfword per bus word. Offsets are USB byte addresses. */
static inline volatile uint32_t *packet_field(uint8_t ep, unsigned offset)
{
    uint16_t base = USB_TABLE;
    return (volatile uint32_t *)(USB_PMA + 2 * (base + 8 * ep + offset));
}

/* The STAT field of one direction of an endpoint, still at its place in the
 * register. Zero means that the direction is disabled. */
static inline uint16_t endpoint_status(unsigned ep, bool in)
{
    return in ? USB_EP(ep) & EP_TX_STATUS : USB_EP(ep) & EP_RX_STATUS;
}

/* Moves the STAT fields under mask to status. The controller toggles a STAT
 * bit that is written as a one, so the write carries the difference between
 * the current state and the wanted one. Both completion flags are written as
 * ones, which leaves them as they are. */
static inline void set_ep_status(unsigned ep, uint16_t mask, uint16_t status)
{
    uint16_t value = USB_EP(ep) & (EP_PRESERVE | mask);
    value ^= status & mask;
    USB_EP(ep) = value | EP_DONE;
}

/* Each clears the completion flag of one direction, which the controller sets
 * after a packet. */
static inline void acknowledge_in(uint8_t ep)
{
    USB_EP(ep) = USB_EP(ep) & (EP_PRESERVE & ~EP_TX_DONE);
}

static inline void acknowledge_out(uint8_t ep)
{
    USB_EP(ep) = USB_EP(ep) & (EP_PRESERVE & ~EP_RX_DONE);
}

void usb_pma_write(const uint8_t *src, uint16_t address, uint16_t size);
void usb_pma_read(uint8_t *dest, uint16_t address, uint16_t size);
void usb_set_status(uint16_t status);
void usb_set_table(uint16_t offset);
void usb_set_type(uint8_t ep, uint16_t type);
void usb_tx_status(uint8_t ep, uint16_t status);
void usb_rx_valid(uint8_t ep);
void usb_clear_kind(uint8_t ep);
void usb_clear_rx_toggle(uint8_t ep);
void usb_clear_tx_toggle(uint8_t ep);
void usb_set_tx_address(uint8_t ep, uint16_t address);
void usb_set_rx_address(uint8_t ep, uint16_t address);
uint16_t usb_tx_address(uint8_t ep);
uint16_t usb_rx_address(uint8_t ep);
void usb_tx_count(uint8_t ep, uint16_t size);
void usb_rx_count(uint8_t ep, uint16_t size);
uint16_t usb_swap16(uint16_t value);

#endif
