#ifndef MAIN_MAPPING_VERSION_H
#define MAIN_MAPPING_VERSION_H

#include "engine.h"
#include "mapping.h"

static inline void get_version(MappingInfo *info)
{
    if (!info)
        return;
    const MappingVersion *version = engine_version();
    if (!version) {
        info->major = 0;
        info->minor = 0;
        info->build = "";
        return;
    }
    info->major = version->major;
    info->minor = version->minor;
    info->build = version->build ? version->build : "";
}

#endif
