/* Natural source-only XInput report/history and guarded submit ABI.
 * The external transport is observed at its entry in offline tests, never run.
 */
#include <stdint.h>
extern uint8_t stock_game[];
extern const uint8_t stock_xinput_button_table[];
extern const uint32_t stock_xinput_dpad_table[];
extern void *stock_memcpy(void *, const void *, unsigned);
extern unsigned stock_transport(const uint8_t *report, unsigned length);

enum {
    XINPUT_BYTES = 20, BUTTON_COUNT = 12, DPAD = 11,
    LEFT_TRIGGER = 12, RIGHT_TRIGGER = 13, BUTTONS = 288,
    REPORT_FLAGS = 332, REPORT_CHANGED = 0x8000,
    AXES = 650, HISTORY = 1500, CURRENT = 1628, REPORT = 1692,
    USB_MODE_GATE = 96, USB_SEND_GATE = 224
};
static inline uint8_t read8(unsigned off) {
    return *(volatile uint8_t *)(stock_game + off);
}
static inline uint16_t read16(unsigned off) {
    return *(volatile uint16_t *)(stock_game + off);
}
static inline uint32_t read32(unsigned off) {
    return *(volatile uint32_t *)(stock_game + off);
}
static inline void write32(unsigned off, uint32_t value) {
    *(volatile uint32_t *)(stock_game + off) = value;
}
static inline __attribute__((always_inline)) void put_le16(volatile uint8_t *out, uint16_t value) {
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

unsigned xinput_submit_native(const uint8_t *report, unsigned length) {
    if (read8(USB_MODE_GATE) != 1 && (read8(USB_SEND_GATE) & 1u))
        return stock_transport(report, length);
    return (unsigned)(uintptr_t)report;
}

void xinput_report_native(void) {
    uint32_t buttons = read32(BUTTONS);
    uint32_t mapped = 0;
    for (unsigned i = 0; i < BUTTON_COUNT; ++i)
        if (buttons & (1u << i))
            mapped |= 1u << stock_xinput_button_table[i];
    unsigned dpad = (unsigned)(int8_t)read8(DPAD);
    uint32_t dp = dpad < 8 ? stock_xinput_dpad_table[dpad] : 0;
    uint16_t ry=read16(AXES+6), rx=read16(AXES+4);
    uint16_t ly=read16(AXES+2), lx=read16(AXES);

    volatile uint8_t *out = stock_game + REPORT;
    out[0] = 0;
    out[1] = XINPUT_BYTES;
    out[2] = (uint8_t)(dp | mapped);
    out[3] = (uint8_t)((mapped >> 8) | ((buttons >> 14) & 12u));
    out[4] = read8(LEFT_TRIGGER);
    out[5] = read8(RIGHT_TRIGGER);
    put_le16(out+6, (uint16_t)(lx ^ 0x8000));
    put_le16(out+8, (uint16_t)(ly ^ 0x8000));
    put_le16(out+10, (uint16_t)(rx ^ 0x8000));
    put_le16(out+12, (uint16_t)(ry ^ 0x8000));
    for (unsigned i = 14; i < XINPUT_BYTES; ++i) out[i] = 0;

    uint8_t *current = stock_game + CURRENT;
    stock_memcpy(current, stock_game + REPORT, XINPUT_BYTES);
    write32(REPORT_FLAGS, read32(REPORT_FLAGS) & ~REPORT_CHANGED);
    for (unsigned i = 0; i < XINPUT_BYTES; ++i)
        if (read8(CURRENT+i) != read8(HISTORY+i))
            write32(REPORT_FLAGS, read32(REPORT_FLAGS) | REPORT_CHANGED);
    if (read32(REPORT_FLAGS) & REPORT_CHANGED) {
        stock_memcpy(stock_game + HISTORY, current, XINPUT_BYTES);
        (void)xinput_submit_native(current, XINPUT_BYTES);
    }
}
