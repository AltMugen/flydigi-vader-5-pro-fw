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

/* Explicit ABI record layout independently checked by the C compiler. */
typedef struct {
    uint8_t reserved0, stage;
    uint16_t remaining;
    uint32_t buffer, cursor;
    uint8_t reserved12[4];
    uint32_t callback;
    uint8_t reserved20, more;
} Ep0Control;
_Static_assert(offsetof(Ep0Control,stage)==EP0_STAGE,"stage ABI");
_Static_assert(offsetof(Ep0Control,remaining)==EP0_REMAINING,"remaining ABI");
_Static_assert(offsetof(Ep0Control,buffer)==EP0_BUFFER,"buffer ABI");
_Static_assert(offsetof(Ep0Control,cursor)==EP0_CURSOR,"cursor ABI");
_Static_assert(offsetof(Ep0Control,callback)==EP0_CALLBACK,"callback ABI");
_Static_assert(offsetof(Ep0Control,more)==EP0_MORE,"more ABI");

uint8_t *usb_ep0_stage_native(volatile uint8_t *context, unsigned requested,
                              const uint8_t *source, unsigned available) {
    volatile Ep0Control *ep0 = (volatile Ep0Control *)context;
    uint16_t want = (uint16_t)requested;
    ep0->stage = 1;
    uint32_t buffer = ep0->buffer;
    ep0->remaining = want;
    ep0->cursor = buffer;
    unsigned more = want > available;
    if (more) {
        want = (uint16_t)available;
        ep0->remaining = want;
    }
    ep0->more = (uint8_t)more;
    if (buffer != (uintptr_t)source && want)
        stock_memcpy((void *)(uintptr_t)buffer, source, want);
    return (uint8_t *)(uintptr_t)buffer;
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
        ((volatile Ep0Control *)context)->callback =
            (uint32_t)(uintptr_t)stock_report_callback;
    return context;
}
