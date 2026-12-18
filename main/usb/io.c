#include "io.h"
#include <string.h>

/* Packet buffers include a pad byte for an odd-length transfer. */
void usb_pma_write(const uint8_t *src, uint16_t address, uint16_t size)
{
    volatile uint16_t *pma = (volatile uint16_t *)(USB_PMA + 2u * address);
    for (unsigned words = (size + 1) / 2; words; --words) {
        uint16_t word;
        memcpy(&word, src, 2);
        *pma = word;
        pma += 2;
        src += 2;
    }
}

void usb_pma_read(uint8_t *dest, uint16_t address, uint16_t size)
{
    const volatile uint32_t *pma = (const volatile uint32_t *)(USB_PMA + 2u * address);
    for (unsigned words = (size + 1) / 2; words; --words) {
        uint16_t word = *pma++;
        memcpy(dest, &word, 2);
        dest += 2;
    }
}

void usb_set_status(uint16_t status)
{
    USB_STATUS = status;
}

void usb_set_table(uint16_t offset)
{
    USB_TABLE = offset & 0xfff8u;
}

void usb_set_type(uint8_t ep, uint16_t type)
{
    USB_EP(ep) = (uint16_t)((USB_EP(ep) & (EP_PRESERVE & ~EP_TYPE)) | type);
}

/* STAT and DTOG bits toggle on a one. Keep both completion flags set
 * in writes that are not acknowledging a packet. */
void usb_tx_status(uint8_t ep, uint16_t status)
{
    uint16_t value = USB_EP(ep) & (EP_PRESERVE | EP_TX_STATUS);
    if (status & 0x10)
        value ^= 0x10;
    if (status & 0x20)
        value ^= 0x20;
    USB_EP(ep) = value | EP_DONE;
}

void usb_rx_valid(uint8_t ep)
{
    uint16_t value = USB_EP(ep) & (EP_PRESERVE | EP_RX_STATUS);
    value ^= EP_RX_VALID;
    USB_EP(ep) = value | EP_DONE;
}

void usb_clear_kind(uint8_t ep)
{
    USB_EP(ep) = (uint16_t)((USB_EP(ep) & (EP_PRESERVE & ~EP_KIND)) | EP_DONE);
}

void usb_clear_rx_toggle(uint8_t ep)
{
    if (USB_EP(ep) & EP_RX_TOGGLE)
        USB_EP(ep) = (USB_EP(ep) & EP_PRESERVE) | EP_DONE | EP_RX_TOGGLE;
}

void usb_clear_tx_toggle(uint8_t ep)
{
    if (USB_EP(ep) & EP_TX_TOGGLE)
        USB_EP(ep) = (USB_EP(ep) & EP_PRESERVE) | EP_DONE | EP_TX_TOGGLE;
}

void usb_set_tx_address(uint8_t ep, uint16_t address)
{
    *packet_field(ep, 0) = address >> 1 << 1;
}

void usb_set_rx_address(uint8_t ep, uint16_t address)
{
    *packet_field(ep, 4) = address >> 1 << 1;
}

uint16_t usb_tx_address(uint8_t ep)
{
    return *(const uint16_t *)packet_field(ep, 0);
}

uint16_t usb_rx_address(uint8_t ep)
{
    return *(const uint16_t *)packet_field(ep, 4);
}

void usb_tx_count(uint8_t ep, uint16_t size)
{
    *packet_field(ep, 2) = size;
}

void usb_rx_count(uint8_t ep, uint16_t size)
{
    uint32_t *count = (uint32_t *)packet_field(ep, 6);
    uint16_t blocks;
    if (size > 62) {
        /* The large-buffer encoding stores the last block index. */
        blocks = size >> 5;
        if (!(size & 31))
            --blocks;
        *count = 0x8000 | (blocks << 10);
    } else {
        blocks = size >> 1;
        if (size & 1)
            ++blocks;
        *count = blocks << 10;
    }
}

uint16_t usb_swap16(uint16_t value)
{
    return __builtin_bswap16(value);
}
