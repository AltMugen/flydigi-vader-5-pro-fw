#ifndef MAIN_USB_REGIONS_H
#define MAIN_USB_REGIONS_H

#include <stdint.h>

typedef struct {
    uint32_t start;
    uint32_t last;
    uint32_t metadata;
} FlashRegion;

extern const FlashRegion regions[2];
extern const FlashRegion *const image_regions[2];

#endif
