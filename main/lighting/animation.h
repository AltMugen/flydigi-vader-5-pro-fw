#ifndef MAIN_ANIMATION_H
#define MAIN_ANIMATION_H

#include <stdint.h>

enum { FRAME_COUNT = 10, LED_COUNT = 10 };

typedef struct {
    uint8_t red, green, blue;
} Color;

typedef struct {
    uint8_t reserved, format, reserved2[2];
    uint8_t last_frame, interval, brightness, led_count;
    uint8_t gradient, reserved9;
    uint8_t mask[LED_COUNT];
    Color frames[FRAME_COUNT][LED_COUNT];
} Animation;

/* Light group of each strip position and of each face button. */
extern const uint8_t strip_leds[6], button_leds[4];

int decode_lighting(const uint8_t *data, uint16_t size, Animation *out);

#endif
