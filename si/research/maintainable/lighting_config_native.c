/* Native source-only SI animation selection and upload ABI.
 * Upload operations below run exclusively on synthetic RAM in tests;
 * no actual animation data is modified and no LED/DMA implementation here.
 */
#include <stdint.h>
extern uint8_t stock_game[], stock_config[];
extern void *stock_memcpy(void *, const void *, unsigned);
extern int stock_memcmp(const void *, const void *, unsigned);
extern void animation_load_header_native(void);
extern void stock_submit(void);
enum {
    BANKS = 22, BANK_BYTES = 320, COLOR_BYTES = 30,
    SELECTED = 9, PENDING = 10, PENDING_VALID = 280,
    MODE = 1960, PHASE = 1964, ACTIVE_BANK = 4677,
    FIRST_BANK = 1113, OUTPUT_GRB = 1928, PHASE_FINISH = 1
};
static inline uint8_t read8(unsigned off) {
    return *(volatile uint8_t *)(stock_game + off);
}
static inline void write8(unsigned off, uint8_t value) {
    *(volatile uint8_t *)(stock_game + off) = value;
}
static inline uint32_t read32(unsigned off) {
    return *(volatile uint32_t *)(stock_game + off);
}
static inline void write32(unsigned off, uint32_t value) {
    *(volatile uint32_t *)(stock_game + off) = value;
}

void animation_select_native(unsigned bank, unsigned mode) {
    /* Stock validates the low byte, then chooses a fallback source if the
     * full argument is outside the actual bank range. Supported caller ABI
     * uses one unsigned-byte bank index; preserve both guards. */
    if ((uint8_t)bank >= BANKS) return;
    if (read8(SELECTED) == bank) {
        if (bank != 0) return;
        if (!stock_memcmp(stock_game + ACTIVE_BANK,
                          stock_config + FIRST_BANK, BANK_BYTES)) return;
    }
    if (read32(PHASE) == PHASE_FINISH) {
        write8(PENDING, (uint8_t)bank);
        write8(PENDING_VALID, 1);
        return;
    }
    write8(SELECTED, (uint8_t)bank);
    unsigned source_bank = bank < BANKS ? bank : 0;
    stock_memcpy(stock_game + ACTIVE_BANK,
                 stock_config + FIRST_BANK + source_bank * BANK_BYTES, BANK_BYTES);
    animation_load_header_native();
    write32(MODE, mode);
    write32(PHASE, mode == 1);
}

void animation_select_default_native(unsigned bank) {
    animation_select_native(bank, 0);
}

void animation_upload_native(const uint8_t *source, unsigned length) {
    if (length != BANK_BYTES) return;
    uint8_t *bank = stock_config + FIRST_BANK;
    if (!stock_memcmp(bank, source, BANK_BYTES)) return;
    stock_memcpy(bank, source, BANK_BYTES);
    if (!read8(SELECTED)) animation_select_default_native(0);
}

void animation_rgb_upload_native(const uint8_t *source, unsigned length) {
    if (length != COLOR_BYTES) return;
    stock_memcpy(stock_game + OUTPUT_GRB, source, COLOR_BYTES);
    stock_submit();
}
