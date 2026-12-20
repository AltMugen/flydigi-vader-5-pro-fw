#include "engine.h"

const MappingVersion mapping_version = {
    1, 10, "Oct 30 2026 17:00:56", "standard", 16, 4
};

const MappingVersion *engine_version(void)
{
    return &mapping_version;
}
