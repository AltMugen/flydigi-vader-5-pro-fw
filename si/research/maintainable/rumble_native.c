/* Native source-only adaptation of the SI amplitude state engine.
 * The local output routine in this stock SI is a single RTS instruction:
 * this source does not drive either physical motor.
 */
#include <stdint.h>
extern uint8_t stock_game[];

enum {
    PROFILE = 34, HOLD_LEFT = 28, RAW_LEFT = 32, LIMIT_LEFT = 35,
    OUTPUT_LEFT = 58, ACTIVE_LEFT = 304, ACTIVE_STRIDE = 4,
    OVERRIDE_ACTIVE = 312, TIMEOUT_LEFT = 30
};

static inline uint8_t read8(unsigned off) {
    return *(volatile uint8_t *)(stock_game + off);
}
static inline void write8(unsigned off, uint8_t value) {
    *(volatile uint8_t *)(stock_game + off) = value;
}

unsigned rumble_map_native(unsigned side, unsigned request) {
    unsigned right = side != 0;
    unsigned hold = HOLD_LEFT + right;
    unsigned active = ACTIVE_LEFT + ACTIVE_STRIDE * right;
    unsigned limit = LIMIT_LEFT + 2 * right;
    unsigned min, max, initial;
    switch (read8(PROFILE)) {
    case 0:
        write8(hold, 0);
        write8(limit, 0);
        write8(limit + 1, 0);
        return 0;
    case 0x60: min = 25; max = 128; initial = right ? 153 : 178; break;
    case 0x90: min = 25; max = 191; initial = right ? 153 : 204; break;
    case 0xb8: min = 51; max = 254; initial = 204; break;
    case 0xe0: min = 76; max = 255; initial = right ? 204 : 255; break;
    default: return (uint8_t)side;
    }
    write8(limit, (uint8_t)min);
    write8(limit + 1, (uint8_t)max);
    if (!read8(hold)) {
        if (read8(active))
            return (uint8_t)(min + request * (max - min) / 255u);
        write8(hold, right ? 5 : 10);
    }
    return initial;
}

/* Source-level expression of stock ABI: no effect and r0 returned unchanged.
 * This is not a driver implementation. Both arguments are observed by oracle. */
__attribute__((noinline))
unsigned rumble_output_noop_native(unsigned left, unsigned right) {
    (void)right;
    return left;
}

unsigned rumble_update_native(unsigned left, unsigned right) {
    write8(OUTPUT_LEFT, 0);
    write8(OUTPUT_LEFT + 1, 0);
    if (!read8(PROFILE)) {
        write8(RAW_LEFT, 0);
        write8(RAW_LEFT + 1, 0);
        write8(HOLD_LEFT, 0);
        write8(HOLD_LEFT + 1, 0);
        return rumble_output_noop_native(read8(OUTPUT_LEFT), 0);
    }
    unsigned amp;
    if (left) {
        amp = rumble_map_native(0, left);
        write8(OUTPUT_LEFT, (uint8_t)amp);
        write8(RAW_LEFT, (uint8_t)left);
        write8(ACTIVE_LEFT, 1);
    } else {
        amp = 0;
        if (read8(ACTIVE_LEFT)) amp = rumble_map_native(0, read8(RAW_LEFT));
        write8(OUTPUT_LEFT, (uint8_t)amp);
        write8(RAW_LEFT, 0);
    }
    unsigned right_amp = 0;
    if (right) {
        right_amp = rumble_map_native(1, right);
        write8(OUTPUT_LEFT + 1, (uint8_t)right_amp);
        write8(RAW_LEFT + 1, (uint8_t)right);
        write8(ACTIVE_LEFT + ACTIVE_STRIDE, 1);
    } else {
        if (read8(ACTIVE_LEFT + ACTIVE_STRIDE))
            right_amp = rumble_map_native(1, read8(RAW_LEFT + 1));
        write8(OUTPUT_LEFT + 1, (uint8_t)right_amp);
        write8(RAW_LEFT + 1, 0);
    }
    return rumble_output_noop_native(read8(OUTPUT_LEFT), right_amp);
}

unsigned rumble_override_native(unsigned amplitude) {
    if (amplitude) {
        write8(OVERRIDE_ACTIVE, 1);
        write8(TIMEOUT_LEFT, 100);
        write8(TIMEOUT_LEFT + 1, 100);
        write8(RAW_LEFT, (uint8_t)amplitude);
        write8(RAW_LEFT + 1, (uint8_t)amplitude);
        return rumble_update_native(amplitude, amplitude);
    }
    write8(OVERRIDE_ACTIVE, 0);
    write8(TIMEOUT_LEFT, 0);
    write8(TIMEOUT_LEFT + 1, 0);
    write8(OUTPUT_LEFT, 0);
    write8(OUTPUT_LEFT + 1, 0);
    write8(RAW_LEFT, 0);
    write8(RAW_LEFT + 1, 0);
    write8(ACTIVE_LEFT, 0);
    write8(ACTIVE_LEFT + ACTIVE_STRIDE, 0);
    return rumble_output_noop_native(0, 0);
}
