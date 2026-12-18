#include "engine.h"

const uint8_t mapping_bits[] = {1, 2, 4, 8, 16, 32, 64, 128};

const MappingVersion mapping_version = {
    1, 10, "Oct 30 2026 17:00:56", "standard", 16, 4
};

const MappingVersion *engine_version(void)
{
    return &mapping_version;
}
