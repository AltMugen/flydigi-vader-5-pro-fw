#include "protocol/dock.h"
#include "display/policy.h"
#include "lighting/animation.h"
#include "protocol/dock_serial.h"
#include "system/status.h"
#include <string.h>

enum { DOCK_LIGHT_COUNT = 12, DOCK_TIMEOUT_MS = 1500 };

/* The payload of DOCK_STATUS from the dock. */
typedef struct {
    uint8_t first, second; /* other than zero while the dock holds a device */
    uint8_t connected;
} DockStatusRequest;

/* And of the answer. */
typedef struct {
    uint8_t battery; /* DeviceStatus.percent, which goes up to 10 */
    uint8_t charging;
    uint8_t indication; /* IndicationMode */
} DockStatusReply;

/* The payload of DOCK_COLORS. */
typedef struct {
    uint8_t count;
    Color lights[];
} DockColors;

_Static_assert(sizeof(DockStatusRequest) == 3 && sizeof(DockStatusReply) == 3 &&
                   sizeof(Color) == 3 && sizeof(DockColors) == 1,
               "dock payloads");

typedef struct {
    DockEventType type;
    uint8_t data[DOCK_LIGHT_COUNT * sizeof(Color)], size;
} DockEvent;

static struct {
    /* What the dock's frames last said. dock_init() clears it. */
    struct {
        bool cable, connected;
        /* Milliseconds left until the dock counts as gone; a frame refills
         * it. Zero when no dock has been heard. */
        uint32_t timeout;
        Color lights[DOCK_LIGHT_COUNT];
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
    dock.line.timeout = DOCK_TIMEOUT_MS;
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
    const DockStatusRequest *request = (const DockStatusRequest *)data;
    if (!request || size < sizeof *request)
        return;
    uint32_t battery = battery_status();
    DockStatusReply reply = {.battery = battery & 15,
                             .charging = (battery >> 4) & 15,
                             .indication = device_status()->extra};
    send_dock_frame(DOCK_STATUS, (const uint8_t *)&reply, sizeof reply);
    keep_alive();
    dock.line.connected = request->connected != 0;
    status_connected(dock.line.connected);
    post_status(1, request->first, request->second, request->connected);
}

/* A count larger than the payload is cut to the whole colors that arrived. */
void handle_dock_colors(const uint8_t *data, uint8_t size)
{
    const DockColors *request = (const DockColors *)data;
    if (!request || size < sizeof *request)
        return;
    uint8_t count = request->count > DOCK_LIGHT_COUNT ? DOCK_LIGHT_COUNT : request->count;
    uint8_t available = (size - sizeof *request) / sizeof(Color);
    if (count > available)
        count = available;
    keep_alive();
    memcpy(dock.line.lights, request->lights, count * sizeof(Color));
    if (policy_dock_lights(device_status()->extra))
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
        enqueue(DOCK_LIGHTS, dock.line.lights, sizeof dock.line.lights);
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
