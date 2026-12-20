#ifndef MAIN_USB_REGIONS_H
#define MAIN_USB_REGIONS_H

#include <stdint.h>

typedef struct {
    uint32_t start;
    uint32_t last;
    uint32_t metadata;
} FlashRegion;

/* The entries of regions. */
enum { SLOT_SPARE, SLOT_APP };

/* The entries of image_regions, which lists the same two slots the other way
 * round. The functions of image.c take one of these. */
typedef enum { IMAGE_APP, IMAGE_SPARE } ImageSlot;

extern const FlashRegion regions[2];
extern const FlashRegion *const image_regions[2];

#endif
