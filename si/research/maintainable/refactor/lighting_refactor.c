/* Native source-only adaptation of SI v3605 animation state.
 * This module is for compile/behavior comparison, not deployment.
 * Volatile accesses preserve the stock RAM interface; no hardware registers.
 * The external submit function is an explicit ABI boundary in the test oracle.
 */
#include <stdint.h>
#include <stddef.h>

enum {
    LED_COMPONENTS = 30, ANIMATION_BANKS = 22, BANK_BYTES = 320,
    BANK_HEADER_BYTES = 20, CHANNELS_PER_LED = 3,
    SELECTED_BANK = 9, PENDING_BANK = 10, TICK = 134, PENDING_VALID = 280,
    RGB_END = 996, RGB_START = 1026, ANIMATION_KEY = 1892,
    ANIMATION_LAST_KEY = 1893, ANIMATION_INTERVAL = 1894,
    ANIMATION_BRIGHTNESS = 1896, ANIMATION_FLAG = 1897,
    RENDERED_RGB = 1898, OUTPUT_GRB = 1928, ANIMATION_MODE = 1960,
    ANIMATION_PHASE = 1964, ACTIVE_BANK = 4677,
    CONFIG_DISPLAY_STATE = 104, CONFIG_FIRST_BANK = 1113,
    BANK_FLAG = 2, BANK_FIRST_KEY = 3, BANK_LAST_KEY = 4,
    BANK_INTERVAL = 5, BANK_BRIGHTNESS = 6,
    PHASE_LOOP = 0, PHASE_FINISH = 1, PHASE_PENDING = 2
};

extern uint8_t stock_game[];
extern uint8_t stock_config[];
extern void *stock_memcpy(void *, const void *, unsigned);
extern void stock_submit(void);

static inline uint8_t read8(unsigned off) {
    return *(volatile uint8_t *)(stock_game + off);
}
static inline void write8(unsigned off, uint8_t n) {
    *(volatile uint8_t *)(stock_game + off) = n;
}
static inline uint16_t read16(unsigned off) {
    return *(volatile uint16_t *)(stock_game + off);
}
static inline void write16(unsigned off, uint16_t n) {
    *(volatile uint16_t *)(stock_game + off) = n;
}
static inline uint32_t read32(unsigned off) {
    return *(volatile uint32_t *)(stock_game + off);
}
static inline void write32(unsigned off, uint32_t n) {
    *(volatile uint32_t *)(stock_game + off) = n;
}
static inline uint8_t clamp_component(int value) {
    return (uint8_t)(value < 0 ? 0 : (value > 255 ? 255 : value));
}
static inline uint8_t scaled_component(unsigned value, unsigned brightness) {
    unsigned product = value * brightness;
    unsigned percentage = product / 100u;
    return (uint8_t)percentage;
}

void animation_load_header_native(void) {
    write8(ANIMATION_KEY, read8(ACTIVE_BANK + BANK_FIRST_KEY));
    write8(ANIMATION_LAST_KEY, read8(ACTIVE_BANK + BANK_LAST_KEY));
    write16(ANIMATION_INTERVAL, (uint16_t)(read8(ACTIVE_BANK + BANK_INTERVAL) * 10u));
    write8(ANIMATION_BRIGHTNESS, read8(ACTIVE_BANK + BANK_BRIGHTNESS));
    write8(ANIMATION_FLAG, read8(ACTIVE_BANK + BANK_FLAG));
    write16(TICK, 0);
}

static inline void advance_keyframe(void) {
    unsigned key = read8(ANIMATION_KEY);
    unsigned brightness = read8(ANIMATION_BRIGHTNESS);
    unsigned first = ACTIVE_BANK + BANK_HEADER_BYTES;
    for (unsigned i = 0; i < LED_COMPONENTS; ++i)
        write8(RGB_START + i, scaled_component(read8(first + key * LED_COMPONENTS + i), brightness));
    unsigned last = read8(ANIMATION_LAST_KEY);
    unsigned next = key + 1u;
    unsigned next_key = (uint8_t)(next % (last + 1u));
    for (unsigned i = 0; i < LED_COMPONENTS; ++i)
        write8(RGB_END + i, scaled_component(read8(first + next_key * LED_COMPONENTS + i), brightness));
    write8(ANIMATION_KEY, (uint8_t)next);
    if ((uint8_t)next > last) {
        write8(ANIMATION_KEY, read8(ACTIVE_BANK + BANK_FIRST_KEY));
        if (read32(ANIMATION_PHASE) == PHASE_FINISH)
            write32(ANIMATION_PHASE, PHASE_PENDING);
    }
}

/* No validity policy added here: the documented fixture domain uses legal key
 * indices, matching existing stock rather than inserting a behavior change. */
void animation_render_native(void) {
    if (read32(ANIMATION_PHASE) == PHASE_PENDING) {
        if (!read8(PENDING_VALID)) return;
        unsigned bank = read8(PENDING_BANK);
        write8(SELECTED_BANK, (uint8_t)bank);
        write8(PENDING_VALID, 0);
        if (bank >= ANIMATION_BANKS) bank = 0;
        stock_memcpy(stock_game + ACTIVE_BANK,
                     stock_config + CONFIG_FIRST_BANK + bank * BANK_BYTES,
                     BANK_BYTES);
        animation_load_header_native();
        write32(ANIMATION_MODE, 0);
        write32(ANIMATION_PHASE, PHASE_LOOP);
    }
    if (*(volatile uint8_t *)(stock_config + CONFIG_DISPLAY_STATE) == 4) return;

    unsigned interval = read16(ANIMATION_INTERVAL);
    int tick = read16(TICK);
    int denominator = interval ? (int)interval : 1;
    for (unsigned i = 0; i < LED_COMPONENTS; ++i) {
        int start = read8(RGB_START + i);
        int end = read8(RGB_END + i);
        write8(RENDERED_RGB + i, clamp_component(start + (end - start) * tick / denominator));
    }
    uint16_t next_tick = (uint16_t)(tick + 1);
    write16(TICK, next_tick);
    if (next_tick >= interval) {
        write16(TICK, 0);
        advance_keyframe();
    }
    for (unsigned i = 0; i < LED_COMPONENTS; i += CHANNELS_PER_LED) {
        write8(OUTPUT_GRB + i, read8(RENDERED_RGB + i + 1));
        write8(OUTPUT_GRB + i + 1, read8(RENDERED_RGB + i));
        write8(OUTPUT_GRB + i + 2, read8(RENDERED_RGB + i + 2));
    }
    stock_submit();
}
