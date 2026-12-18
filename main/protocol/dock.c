#include "dock_internal.h"
#include "system/status.h"
#include "system/settings.h"
#include <string.h>

static Dock dock;
static uint8_t pending;

static void set_dock_cable(uint8_t cable)
{
    if (dock.cable == cable)
        return;
    dock.cable = cable;
    LinkState state = *link_state();
    state.cable = cable;
    update_record(UPDATE_LINK, &state, sizeof state, 0);
    status_cable(cable);
}

void dock_init(void)
{
    memset(&dock, 0, sizeof dock);
}

void dock_keep_alive(void)
{
    dock.timeout = 1500;
    set_dock_cable(1);
}

void dock_tick(uint32_t elapsed)
{
    if (!dock.timeout)
        return;
    if (dock.timeout > elapsed) {
        dock.timeout -= elapsed;
        return;
    }
    dock.timeout = 0;
    dock.connected = 0;
    status_connected(0);
    set_dock_cable(0);
    post_dock_status(0, 0, 0, 0);
}

void set_dock_connected(uint8_t connected)
{
    dock.connected = !!connected;
    status_connected(dock.connected);
}

const Color *dock_colors(void)
{
    return dock.lights;
}

Dock *dock_state(void)
{
    return &dock;
}

void mark_dock_colors(void)
{
    pending = 1;
}

uint8_t dock_colors_pending(void)
{
    return pending;
}

void clear_dock_colors(void)
{
    pending = 0;
}
