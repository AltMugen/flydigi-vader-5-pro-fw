/* Native source-only USB configuration descriptor assembly and registration.
 * Pure RAM and existing constant tables. Actual callbacks are not invoked by
 * this module unless explicitly present in caller's configuration part table.
 * Tests allow only the two verified descriptor builders, no hardware hooks.
 */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern const uint8_t stock_config_headers[];
extern const uint8_t stock_interface_template[];
extern const uint8_t stock_mass_template[];
extern void stock_hid_setup(void), stock_hid_reset(void), stock_hid_aux_setup(void);
extern void stock_mass_setup(void), stock_mass_reset(void);
extern void stock_assert(void);
extern void stock_fault(void);
extern void *stock_memcpy(void *,const void *,unsigned);
extern void *stock_memset(void *,int,unsigned);

enum {
 MODE = 0x5c, CONTEXT = 0x19c, SETUP_CALLBACKS = 0x220, RESET_CALLBACKS = 0x234,
 CONFIG_SLOTS = 0x370, CONTROLLER_STRIDE = 20, MAX_INTERFACE = 5,
 PARTS = 5, CONFIG_LIMIT = 512, HEADER_BYTES = 9,
 HID_X360_OFFSET = 0x5cd, HID_X360_SIZE = 130, HID_OTHER_SIZE = 32,
 MASS_SIZE = 23
};
typedef unsigned (*UsbPart)(unsigned, uint8_t *, volatile unsigned *);
static inline __attribute__((always_inline)) unsigned mode(void) {
    return *(volatile uint8_t *)(stock_game+MODE);
}
static inline uint32_t context_address(void) {
    return *(volatile uint32_t *)(stock_game+CONTEXT);
}
static inline __attribute__((always_inline)) unsigned register_callback(unsigned index, uintptr_t callback, unsigned base) {
    if (index > MAX_INTERFACE) return 0;
    uint32_t context = context_address();
    if (context)
        *(volatile uint32_t *)(uintptr_t)(context+base+4u*index) = (uint32_t)callback;
    return index;
}

unsigned usb_register_setup_native(unsigned index, uintptr_t callback) {
    return register_callback(index, callback, SETUP_CALLBACKS);
}
unsigned usb_register_reset_native(unsigned index, uintptr_t callback) {
    return register_callback(index, callback, RESET_CALLBACKS);
}

uint8_t *usb_config_register_part_native(unsigned controller, unsigned slot, uintptr_t callback) {
    uint8_t *table = stock_game + CONFIG_SLOTS + controller * CONTROLLER_STRIDE;
    /* Stock's explicit six-index gate includes slot5, adjacent to next
     * controller record. Preserve exact existing behavior, do not extend API. */
    if (slot < 6) {
        *(volatile uint32_t *)(table + slot * 4) = (uint32_t)callback;
        return table;
    }
    return stock_memset(table, 0, CONTROLLER_STRIDE);
}

unsigned usb_hid_part_native(unsigned controller, uint8_t *dest, volatile unsigned *index) {
    (void)controller;
    unsigned m = mode();
    unsigned length = m == 10 ? HID_X360_SIZE : HID_OTHER_SIZE;
    const uint8_t *source = stock_interface_template + (m == 10 ? HID_X360_OFFSET : 0);
    stock_memcpy(dest, source, length);
    dest[2] = (uint8_t)*index;
    if (usb_register_setup_native(*index,(uintptr_t)stock_hid_setup) != *index)
        {stock_assert();for(;;){}}
    if (usb_register_reset_native(*index,(uintptr_t)stock_hid_reset) != *index)
        {stock_assert();for(;;){}}
    m = mode();
    if (m == 12) {
        ++*index;
        if (usb_register_setup_native(*index,(uintptr_t)stock_hid_aux_setup) != *index)
            {stock_assert();for(;;){}}
        m = mode();
    }
    dest[16] = (uint8_t)(m == 10 ? 120 : 203);
    dest[17] = 0;
    ++*index;
    return m == 10 ? HID_X360_SIZE : HID_OTHER_SIZE;
}

unsigned usb_mass_part_native(unsigned controller, uint8_t *dest, volatile unsigned *index) {
    (void)controller;
    stock_memcpy(dest, stock_mass_template, MASS_SIZE);
    dest[2] = (uint8_t)*index;
    usb_register_setup_native(*index, (uintptr_t)stock_mass_setup);
    usb_register_reset_native(*index, (uintptr_t)stock_mass_reset);
    ++*index;
    return MASS_SIZE;
}

unsigned usb_config_build_native(unsigned controller,uint8_t *out) {
    volatile unsigned index = 0;
    uint8_t *cursor = out + HEADER_BYTES;
    const uint8_t *header = stock_config_headers + (mode()==12 ? 0 : HEADER_BYTES);
    stock_memcpy(out,header,HEADER_BYTES);
    volatile uint32_t *parts = (volatile uint32_t *)(stock_game+CONFIG_SLOTS+controller*CONTROLLER_STRIDE);
    for (unsigned i=0;i<PARTS;++i) {
        UsbPart part = (UsbPart)(uintptr_t)parts[i];
        if (!part) break;
        unsigned length = part(controller,cursor,&index);
        if (!length) {stock_fault();return 0;}
        cursor += length;
        if ((unsigned)(cursor-out) > CONFIG_LIMIT) return 0;
    }
    unsigned length = (unsigned)(cursor-out);
    out[2]=(uint8_t)length;out[3]=(uint8_t)(length>>8);out[4]=(uint8_t)index;
    return length;
}
