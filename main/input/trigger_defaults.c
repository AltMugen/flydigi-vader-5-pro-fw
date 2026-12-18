#include <stdint.h>

const uint32_t trigger_timing[2] = {1000, 160};

const uint8_t trigger_filter[4] = {
    0, 64, 1, 0,
};

const uint8_t trigger_range[4] = {
    1, 180, 0, 50,
};

const uint8_t trigger_press[4] = {
    0, 180, 20, 1,
};

const char log_grip[] = "RT g p%u c%u u%u";

const char log_trigger[] = "RT t p%u c%u u%u";
