#include "patch.h"
#include "version.h"

void mapping_build_info(MappingInfo *info)
{
    get_version(info);
}

int mapping_binding(const uint8_t *data, unsigned size, uint8_t source, Binding *binding,
                    uint8_t *target)
{
    return xmul_binding(data, size, source, binding, target);
}

int mapping_set_button(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                       uint8_t target, uint8_t flags)
{
    return xmul_set_button(data, size, limit, source, target, flags);
}

int mapping_set_turbo(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t target)
{
    return xmul_set_turbo(data, size, limit, source, target);
}

int mapping_set_grip(uint8_t *data, unsigned *size, unsigned limit, uint8_t level)
{
    return xmul_set_grip(data, size, limit, level);
}

int mapping_set_stick(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t axis)
{
    return xmul_set_stick(data, size, limit, source, axis);
}
