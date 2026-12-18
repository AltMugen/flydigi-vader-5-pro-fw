#ifndef MAIN_ANIMATION_H
#define MAIN_ANIMATION_H

#include <stdint.h>

typedef struct {
    uint8_t red, green, blue;
} Color;

typedef struct {
    uint8_t header[20];
    Color colors[100];
} Animation;

extern const Color primary_palette[5], secondary_palette[5], gradient[100];
int decode_lighting(const uint8_t *data, uint16_t size, Animation *out);

#endif
