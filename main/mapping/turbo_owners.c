#include "runtime.h"

void add_turbo_owner(uint8_t key, uint16_t interval, MappingRuntime *rt, uint8_t source)
{
    if (mapping_config.version < 10 || source >= 64) {
        start_turbo(key, interval, rt);
        return;
    }
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (turbo->phase && turbo->button == key) {
            turbo->owners |= UINT64_C(1) << source;
            return;
        }
    }
    start_turbo(key, interval, rt);
    for (int i = 0; i < 2; ++i) {
        Turbo *turbo = &rt->turbo[i];
        if (turbo->phase && turbo->button == key)
            turbo->owners = UINT64_C(1) << source;
    }
}
