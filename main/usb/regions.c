#include "usb/regions.h"

/* The boot code below the application has the same table. It installs the
 * spare slot over the application once the spare slot's activation record
 * holds the CRC and length of a complete image. */
enum {
    APP_START = 0x08005000,
    APP_LAST = 0x0803ffff,
    APP_RECORD = 0x08003000,
    SPARE_START = 0x08040000,
    SPARE_LAST = 0x0807ffff,
    SPARE_RECORD = 0x08004000,
};

const FlashRegion regions[] = {
    [SLOT_SPARE] = {SPARE_START, SPARE_LAST, SPARE_RECORD},
    [SLOT_APP] = {APP_START, APP_LAST, APP_RECORD},
};

const FlashRegion *const image_regions[] = {
    [IMAGE_APP] = &regions[SLOT_APP],
    [IMAGE_SPARE] = &regions[SLOT_SPARE],
};
