#include "runtime.h"

void runtime_reset(MappingRuntime *rt)
{
    reset_gyro_mapping();
    clear_events(&rt->events);
    rt->held = 0;
    rt->buttons = 0;
    rt->changed = 0;
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        reset_button(&rt->keys[i]);
        rt->keys[i].down = 0;
        rt->holds[i] = 0;
    }
    memset(rt->key_refs, 0, sizeof rt->key_refs);
    memset(rt->modifier_refs, 0, sizeof rt->modifier_refs);
    rt->mouse_x = 0;
    rt->mouse_y = 0;
    reset_zones(&rt->zones);
}

void runtime_clear(MappingRuntime *rt)
{
    if (!rt)
        return;
    memset(rt, 0, sizeof *rt);
    events_init(&rt->events);
    init_zones(&rt->zones);
    runtime_reset(rt);
}
