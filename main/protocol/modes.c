#include <stdint.h>

const uint8_t mode_routes[6] = {3, 0, 2, 2, 4, 4};

/* Received mode IDs start at 1. Unassigned IDs have no transition. */
const uint8_t mode_lookup[52] = {
    1, 2, 3, 4, 5, 6,
    [16] = 1, [18] = 5,
    [32] = 1, 3,
    [48] = 2, 4, 5, 6,
};
