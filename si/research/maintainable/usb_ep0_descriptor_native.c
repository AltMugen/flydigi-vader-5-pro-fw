/* Native source-only adaptation of EP0 RAM descriptor staging and HID
 * descriptor selection. No USB register access, DMA, or actual bus hook.
 */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern const uint8_t stock_hid_descriptor_table[];
extern void stock_report_callback(void);
extern void *stock_memcpy(void *, const void *, unsigned);

enum {
    EP0_STAGE = 1, EP0_REMAINING = 2, EP0_BUFFER = 4,
    EP0_CURSOR = 8, EP0_CALLBACK = 16, EP0_MORE = 21,
    MODE = 0x5c, REPORT_CALLBACK_GATE = 0x19c,
    MODE_X360 = 10, X360_HID_LENGTH = 120, OTHER_HID_LENGTH = 203,
    OTHER_HID_OFFSET = 0x27e
};

uint8_t *usb_ep0_stage_native(volatile uint8_t *context, unsigned requested,
                              const uint8_t *source, unsigned available) {
    uint16_t want = (uint16_t)requested;
    context[EP0_STAGE] = 1;
    uint8_t *buffer = (uint8_t *)(uintptr_t)*(volatile uint32_t *)(context + EP0_BUFFER);
    *(volatile uint16_t *)(context + EP0_REMAINING) = want;
    *(volatile uint32_t *)(context + EP0_CURSOR) = (uint32_t)(uintptr_t)buffer;
    unsigned more = want > available;
    if (more) {
        want = (uint16_t)available;
        *(volatile uint16_t *)(context + EP0_REMAINING) = want;
    }
    context[EP0_MORE] = (uint8_t)more;
    if (buffer != source && want) stock_memcpy(buffer, source, want);
    return buffer;
}

unsigned usb_hid_descriptor_length_native(unsigned index) {
    if (index != 0 && index != 3) return 0;
    return *(volatile uint8_t *)(stock_game + MODE) == MODE_X360 ?
        X360_HID_LENGTH : OTHER_HID_LENGTH;
}

const uint8_t *usb_hid_descriptor_pointer_native(unsigned index) {
    if (index != 0 && index != 3) return NULL;
    return stock_hid_descriptor_table +
        (*(volatile uint8_t *)(stock_game + MODE) == MODE_X360 ? 0 : OTHER_HID_OFFSET);
}

volatile uint8_t *usb_report_callback_native(volatile uint8_t *context) {
    if (*(volatile uint32_t *)(stock_game + REPORT_CALLBACK_GATE))
        *(volatile uint32_t *)(context + EP0_CALLBACK) =
            (uint32_t)(uintptr_t)stock_report_callback;
    return context;
}
