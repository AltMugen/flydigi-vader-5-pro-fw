/* Native source-only adaptation of analog normalization.
 * The RAM ABI is kept explicit; no peripheral or HID routines.
 */
#include <stdint.h>
extern uint8_t stock_game[];

enum {
    RAW_X = 2992, RAW_Y = 2995, AXIS_MAGNITUDE = 2998,
    DEADZONE_X = 3001, DEADZONE_Y = 3004, DEADZONE_MAGNITUDE = 3007,
    NORMALIZE_RADIUS = 115, RADIAL_THRESHOLD = 31
};

/* Preserve the original adjacent-termination integer Newton method. */
int16_t analog_magnitude_native(int16_t x, int16_t y) {
    uint32_t sum = (uint32_t)((int32_t)x*x) + (uint32_t)((int32_t)y*y);
    if (!(sum & 0x7fffffffu)) return 0;
    if ((sum & 0x7fffffffu) == 1) return 1;
    uint32_t n = sum >> 1, old;
    do {
        old = n;
        n = (sum / old + old) >> 1;
    } while (n != old-1 && n != old+1 && n != old);
    return (int16_t)(n - (n*n > sum));
}

int8_t analog_clamp_native(int32_t value) {
    if (value > 127) return 127;
    if (value <= -127) return -127;
    return (int8_t)value;
}

uint8_t analog_normalize_native(unsigned axis) {
    volatile uint8_t *g = stock_game + axis;
    int16_t x = (int8_t)g[RAW_X], y = (int8_t)g[RAW_Y];
    int16_t mag = analog_magnitude_native(x, y);
    int16_t divisor = mag <= NORMALIZE_RADIUS ? NORMALIZE_RADIUS : mag;
    int16_t normalized_magnitude = mag <= NORMALIZE_RADIUS ? mag*128/NORMALIZE_RADIUS : 127;
    int16_t normalized_x = x*128/divisor, normalized_y = y*128/divisor;
    g[RAW_X] = (uint8_t)analog_clamp_native(normalized_x);
    g[RAW_Y] = (uint8_t)analog_clamp_native(normalized_y);
    g[AXIS_MAGNITUDE] = (uint8_t)analog_clamp_native(normalized_magnitude);

    int16_t dx = 0, dy = 0, deadzone_magnitude = 0;
    if (normalized_magnitude >= RADIAL_THRESHOLD) {
        int32_t factor = normalized_magnitude*168 - 5040;
        int32_t denominator = normalized_magnitude*128;
        dx = (int16_t)(normalized_x * factor / denominator);
        dy = (int16_t)(normalized_y * factor / denominator);
        deadzone_magnitude = analog_magnitude_native(dx,dy);
    }
    g[DEADZONE_X] = (uint8_t)analog_clamp_native(dx);
    g[DEADZONE_Y] = (uint8_t)analog_clamp_native(dy);
    uint8_t result = (uint8_t)analog_clamp_native(deadzone_magnitude);
    g[DEADZONE_MAGNITUDE] = result;
    return result;
}
