#include "engine.h"
#include "runtime.h"

MappingRuntime runtime;
static uint8_t ready;

int engine_init(void)
{
    if (ready)
        return 0;
    memset(&runtime, 0, sizeof runtime);
    runtime_init(&runtime);
    memset(&mapping_config, 0, sizeof mapping_config);
    mapping_config.version = 5;
    mapping_config.hold_ms = 300;
    mapping_config.double_ms = 200;
    mapping_config.layer_count = 1;
    mapping_config.slot_count = 1;
    clear_layer();
    ready = 1;
    reset_buttons(&mapping_config, &runtime);
    curves_init();
    return 0;
}

int engine_load(const uint8_t *data, uint32_t size)
{
    if (!ready)
        return 1;
    if (!data)
        return 2;
    if (!size)
        return 6;
    return load_mapping(&mapping_config, data, size) ? 0 : 5;
}
