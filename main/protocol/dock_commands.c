#include "dock_internal.h"
#include "system/pairing.h"
#include "system/status.h"

void handle_dock_status(const uint8_t *data, uint8_t size)
{
    if (!data || size < 3)
        return;
    uint32_t battery = battery_status();
    uint8_t reply[3];
    reply[0] = battery & 15;
    reply[1] = (battery >> 4) & 15;
    reply[2] = link_state()->extra;
    send_dock_frame(DOCK_STATUS, reply, sizeof reply);
    dock_keep_alive();
    set_dock_connected(data[2]);
    post_dock_status(1, data[0], data[1], data[2]);
}

void handle_dock_colors(const uint8_t *data, uint8_t size)
{
    if (!data || !size)
        return;
    uint8_t count = data[0] > 12 ? 12 : data[0];
    if (count * sizeof(Color) + 1 > size)
        count = (size - 1) / 3;
    dock_keep_alive();
    Dock *dock = dock_state();
    for (uint8_t i = 0; i < count; ++i) {
        dock->lights[i].red = data[1 + i * 3];
        dock->lights[i].green = data[2 + i * 3];
        dock->lights[i].blue = data[3 + i * 3];
    }
    uint8_t mode = link_state()->extra;
    if (mode == 4 || mode == 5)
        mark_dock_colors();
}
