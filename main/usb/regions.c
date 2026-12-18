#include <stdint.h>

typedef struct {
    uint32_t start;
    uint32_t last;
    uint32_t limit;
} FlashRegion;

static const FlashRegion regions[] = {
    {0x08040000, 0x0807ffff, 0x08004000},
    {0x08005000, 0x0803ffff, 0x08003000},
};

const FlashRegion *const image_regions[] = {&regions[1], &regions[0]};
