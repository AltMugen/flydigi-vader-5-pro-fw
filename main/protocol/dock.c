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
    DockEventType type;
    uint8_t data[36], size;
} DockEvent;

static struct {
    /* What the dock's frames last said. dock_init() clears it. */
    struct {
        bool cable, connected;
        /* Milliseconds left until the dock counts as gone; a frame refills
         * it. Zero when no dock has been heard. */
        uint32_t timeout;
        Color lights[12];
    } line;
    /* Set when the dock sent lights the display is showing; the next update
     * queues them as an event. dock_init() leaves it as it is. */
    bool colors_pending;
    /* The events the display code has yet to take, oldest at head. */
    DockEvent events[2];
    uint8_t head, tail, count;
} dock;

static bool enqueue(DockEventType type, const void *data, uint8_t size)
{
    if (dock.count >= 2)
        return false;
    DockEvent *event = &dock.events[dock.tail];
    event->type = type;
    event->size = size;
    if (data && size)
        memcpy(event->data, data, size);
    dock.tail = (dock.tail + 1) % 2;
    ++dock.count;
    return true;
}

static void post_status(uint8_t active, uint8_t first, uint8_t second, uint8_t connected)
{
    uint8_t report[] = {active, first, second, connected};
    enqueue(DOCK_CONNECTION, report, sizeof report);
}

static void set_dock_cable(bool cable)
{
    if (dock.line.cable == cable)
        return;
    dock.line.cable = cable;
    status_cable(cable);
}

static void keep_alive(void)
{
    dock.line.timeout = 1500;
    set_dock_cable(true);
}

static void check_timeout(uint32_t elapsed)
{
    if (!dock.line.timeout)
        return;
    if (dock.line.timeout > elapsed) {
        dock.line.timeout -= elapsed;
        return;
    }
    dock.line.timeout = 0;
    dock.line.connected = false;
    status_connected(false);
    set_dock_cable(false);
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
    dock.line.connected = data[2] != 0;
    status_connected(dock.line.connected);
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
        dock.line.lights[i].red = data[1 + i * 3];
        dock.line.lights[i].green = data[2 + i * 3];
        dock.line.lights[i].blue = data[3 + i * 3];
    }
    uint8_t mode = device_status()->extra;
    if (mode == MODE_DOCK_CHARGING || mode == MODE_DOCK_LIGHTS)
        dock.colors_pending = true;
}

void dock_init(void)
{
    dock.head = 0;
    dock.tail = 0;
    dock.count = 0;
    dock_serial_init();
    memset(&dock.line, 0, sizeof dock.line);
}

void dock_update(uint32_t elapsed)
{
    process_dock_frame();
    check_timeout(elapsed);
    if (dock.colors_pending) {
        enqueue(DOCK_LIGHTS, dock.line.lights, sizeof dock.events[0].data);
        dock.colors_pending = false;
    }
}

bool dock_active(void)
{
    return dock.count != 0;
}

bool next_dock_event(DockEventType *type, uint8_t *data, uint8_t capacity, uint8_t *length)
{
    if (!dock.count)
        return false;
    DockEvent *event = &dock.events[dock.head];
    uint8_t size = event->size < capacity ? event->size : capacity;
    if (type)
        *type = event->type;
    if (length)
        *length = size;
    if (data && size)
        memcpy(data, event->data, size);
    dock.head = (dock.head + 1) % 2;
    --dock.count;
    return true;
}
