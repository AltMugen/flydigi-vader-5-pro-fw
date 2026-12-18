#include <stdint.h>

typedef struct {
    uint16_t version;
    const char *build;
    const char *name;
    uint16_t max_layers;
    uint16_t slots;
} MappingVersion;

const uint8_t mapping_bits[] = {1, 2, 4, 8, 16, 32, 64, 128};

const MappingVersion mapping_version = {
    0x0a01, "Oct 30 2026 17:00:56", "standard", 16, 4
};
