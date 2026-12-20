#include "protocol/dock.h"
#include "lighting/animation.h"
#include "protocol/dock_serial.h"
#include "system/pairing.h"
#include "system/settings.h"
#include "system/status.h"
#include <string.h>

/* The indication modes in which the display shows the dock's lights. The
 * display code keeps the mode in DeviceStatus.extra; the values are those of
 * IND_DOCK_CHARGING and IND_DOCK_LIGHTS in display/indication.c, which has no
 * header to take them from yet. */
enum { MODE_DOCK_CHARGING = 4, MODE_DOCK_LIGHTS = 5 };

typedef struct {
    uint8_t type, data[36], size;
} DockEvent;

static struct {
    uint8_t cable, connected;
    uint32_t timeout;
    Color lights[12];
} dock;

/* The lights wait here until the next update queues them as an event. */
static uint8_t colors_pending;
static DockEvent events[2];
static uint8_t head, tail, count;

static int enqueue(uint8_t type, const void *data, uint8_t size)
{
    if (count >= 2)
        return 0;
    DockEvent *event = &events[tail];
    event->type = type;
    event->size = size;
    if (data && size)
        memcpy(event->data, data, size);
    tail = (tail + 1) % 2;
    ++count;
    return 1;
}

static void post_status(uint8_t active, uint8_t first, uint8_t second, uint8_t connected)
{
    uint8_t report[] = {active, first, second, connected};
    enqueue(DOCK_CONNECTION, report, sizeof report);
}

static void set_dock_cable(uint8_t cable)
{
    if (dock.cable == cable)
        return;
    dock.cable = cable;
    status_cable(cable);
}

static void keep_alive(void)
{
    dock.timeout = 1500;
    set_dock_cable(1);
}

static void check_timeout(uint32_t elapsed)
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
    post_status(0, 0, 0, 0);
}

void handle_dock_status(const uint8_t *data, uint8_t size)
{
    if (!data || size < 3)
        return;
    uint32_t battery = battery_status();
    uint8_t reply[3];
    reply[0] = battery & 15;
    reply[1] = (battery >> 4) & 15;
    reply[2] = device_status()->extra;
    send_dock_frame(DOCK_STATUS, reply, sizeof reply);
    keep_alive();
    dock.connected = !!data[2];
    status_connected(dock.connected);
    post_status(1, data[0], data[1], data[2]);
}

void handle_dock_colors(const uint8_t *data, uint8_t size)
{
    if (!data || !size)
        return;
    uint8_t count = data[0] > 12 ? 12 : data[0];
    if (count * sizeof(Color) + 1 > size)
        count = (size - 1) / 3;
    keep_alive();
    for (uint8_t i = 0; i < count; ++i) {
        dock.lights[i].red = data[1 + i * 3];
        dock.lights[i].green = data[2 + i * 3];
        dock.lights[i].blue = data[3 + i * 3];
    }
    uint8_t mode = device_status()->extra;
    if (mode == MODE_DOCK_CHARGING || mode == MODE_DOCK_LIGHTS)
        colors_pending = 1;
}

void dock_init(void)
{
    head = 0;
    tail = 0;
    count = 0;
    dock_serial_init();
    memset(&dock, 0, sizeof dock);
}

void dock_update(uint32_t elapsed)
{
    process_dock_frame();
    check_timeout(elapsed);
    if (colors_pending) {
        enqueue(DOCK_LIGHTS, dock.lights, sizeof events[0].data);
        colors_pending = 0;
    }
}

uint8_t dock_active(void)
{
    return count != 0;
}

int next_dock_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length)
{
    if (!count)
        return 0;
    DockEvent *event = &events[head];
    uint8_t size = event->size < capacity ? event->size : capacity;
    if (type)
        *type = event->type;
    if (length)
        *length = size;
    if (data && size)
        memcpy(data, event->data, size);
    head = (head + 1) % 2;
    --count;
    return 1;
}
