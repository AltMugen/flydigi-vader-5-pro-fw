#include "base/bytes.h"
#include "base/trace.h"
#include "protocol/handlers.h"
#include "protocol/command.h"
#include "system/device.h"
#include "system/status.h"
#include "mapping/mapping.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    uint8_t model;
    char name[20]; /* DeviceInfo.name, without a terminator when it is full */
} ProductReply;

/* Little-endian, like everything but the versions in DeviceInfoReply. */
typedef struct {
    uint16_t global, mapping, lighting;
} FormatVersions;

typedef struct {
    uint8_t model;
    uint8_t connection; /* connection_type() */
    uint8_t unknown[4];
    uint8_t battery; /* the step in bits 0 to 4, charging from bit 5 */
    uint8_t revision[2];
    uint8_t unknown9;
    /* Each with its high byte first. What separates them is zero and has no
     * known meaning. */
    uint8_t main_version[2], unknown12[2];
    uint8_t board_version[2], unknown16[2];
    uint8_t aux_version[2], unknown20[2];
    uint8_t radio_version[2];
    uint8_t features; /* FEATURE_IMU to FEATURE_TRIGGER_VIBRATION */
} DeviceInfoReply;

_Static_assert(sizeof(ProductReply) == 21 && sizeof(FormatVersions) == 6, "identity replies");
_Static_assert(sizeof(DeviceInfoReply) == 25 && offsetof(DeviceInfoReply, main_version) == 10,
               "device information reply");

int get_product(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    const DeviceInfo *device = device_info();
    ProductReply product = {.model = device->model};
    if (device->name[0])
        memcpy(product.name, device->name, sizeof(product.name));
    else
        strncpy(product.name, product_name, sizeof(product.name));
    return reply_data(CMD_PRODUCT, &product, sizeof(product), reply);
}

int get_serial(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    const DeviceInfo *device = device_info();
    uint8_t serial[sizeof(device->serial)];
    memcpy(serial, &device->serial, sizeof(serial));
    return reply_data(CMD_SERIAL, serial, sizeof(serial), reply);
}

int get_protocol_versions(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    enum { GLOBAL_VERSION = 22, LIGHTING_VERSION = 10 };
    MappingInfo info;
    mapping_info(&info);
    FormatVersions versions = {.global = GLOBAL_VERSION,
                               .mapping = info.major * 100 + info.minor,
                               .lighting = LIGHTING_VERSION};
    return reply_data(CMD_PROTOCOL_VERSIONS, &versions, sizeof(versions), reply);
}

static uint8_t connection_type(void)
{
    Transport transport = device_status()->transport;
    if (transport == TRANSPORT_CABLE)
        return 0;
    return transport == TRANSPORT_INJECTED ? 2 : 1;
}

static void put_version(uint8_t out[2], const uint8_t version[2])
{
    out[0] = version[1];
    out[1] = version[0];
}

/* Traces a radio version older than this firmware wants. The trace calls the
 * dongle's radio TL and that of the other modes JL. */
static void check_radio_version(void)
{
    enum { JL_MINIMUM = 0x0102, TL_MINIMUM = 0x1038 };
    int16_t radio = (int16_t)get_le16(device_info()->radio_version);
    bool tl = on_dongle(device_status()->mode);
    int16_t minimum = tl ? TL_MINIMUM : JL_MINIMUM;
    if (radio > 0 && radio < minimum)
        trace_log("VER WARN %s %04X<min%04X", tl ? "TL" : "JL", radio, minimum);
}

int get_versions(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    const DeviceInfo *device = device_info();
    DeviceInfoReply info = {
        .model = device->model,
        .connection = connection_type(),
        .battery = (device_status()->battery_step & 31) | (device_status()->charging << 5),
        .revision = {(device->revision[0] & 15) | (device->revision[1] << 4), device->revision[2]},
        .features = device->features,
    };
    put_version(info.main_version, device->main_version);
    put_version(info.board_version, device->board_version);
    put_version(info.aux_version, device->aux_version);
    put_version(info.radio_version, device->radio_version);
    check_radio_version();
    return reply_data(CMD_DEVICE_INFO, &info, sizeof(info), reply);
}
