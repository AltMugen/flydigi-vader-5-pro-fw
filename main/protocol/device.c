#include "command.h"
#include "log.h"
#include "system/device.h"
#include "system/status.h"
#include "mapping/patch.h"
#include <string.h>

extern const char product_name[3], tl_name[], jl_name[], log_version_warning[];

static int get_product(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    const DeviceInfo *device = device_info();
    uint8_t info[21];
    memset(info, 0, sizeof(info));
    info[0] = device->model;
    if (device->name[0])
        memcpy(info + 1, device->name, sizeof(device->name));
    else
        strncpy((char *)info + 1, product_name, sizeof(device->name));
    build_reply(0x0f, 0, info, sizeof(info), reply);
    return REPORT_SIZE;
}

static int get_serial(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    const DeviceInfo *device = device_info();
    uint8_t serial[sizeof(device->serial)];
    memcpy(serial, &device->serial, sizeof(serial));
    build_reply(0x04, 0, serial, sizeof(serial), reply);
    return REPORT_SIZE;
}

static int get_mapping_version(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    uint8_t versions[6];
    MappingInfo info;
    memset(versions, 0, sizeof(versions));
    mapping_build_info(&info);
    uint16_t version = info.major * 100 + info.minor;
    versions[0] = 22;
    versions[1] = 0;
    versions[2] = version;
    versions[3] = version >> 8;
    versions[4] = 10;
    versions[5] = 0;
    build_reply(0x07, 0, versions, sizeof(versions), reply);
    return REPORT_SIZE;
}

static uint8_t connection_type(void)
{
    uint8_t transport = link_state()->transport;
    if (!transport)
        return 0;
    return transport == 2 ? 2 : 1;
}

static uint16_t read_version(const uint8_t *bytes)
{
    uint16_t version;
    memcpy(&version, bytes, sizeof(version));
    return version;
}

static void put_version(uint8_t *out, const uint8_t *bytes)
{
    uint16_t version = read_version(bytes);
    out[0] = version >> 8;
    out[1] = version;
}

static int get_versions(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    const DeviceInfo *device = device_info();
    uint8_t info[25];
    memset(info, 0, sizeof(info));
    info[0] = device->model;
    link_state();  /* The release samples the link twice before reading battery state. */
    info[1] = connection_type();
    info[6] = (link_state()->battery_step & 31) | (link_state()->battery_low << 5);
    info[7] = (device->revision[0] & 15) | (device->revision[1] << 4);
    info[8] = device->revision[2];
    put_version(info + 10, device->main_version);
    put_version(info + 14, device->versions[0]);
    put_version(info + 18, device->versions[1]);
    put_version(info + 22, device->radio_version);
    info[24] = device->revision[3];

    int16_t radio = read_version(device->radio_version);
    int tl = link_state()->mode == 1 || link_state()->mode == 3;
    const char *chip = NULL;
    uint16_t minimum = 0;
    if (tl) {
        if (radio > 0 && radio < 0x1038) {
            chip = tl_name;
            minimum = 0x1038;
        }
    } else if (radio > 0 && radio < 0x0102) {
        chip = jl_name;
        minimum = 0x0102;
    }
    if (chip)
        trace_log(log_version_warning, chip, radio, minimum);
    build_reply(0x01, 0, info, sizeof(info), reply);
    return REPORT_SIZE;
}

void register_device_commands(void)
{
    register_command(0x01, get_versions);
    register_command(0x04, get_serial);
    register_command(0x07, get_mapping_version);
    register_command(0x0f, get_product);
}
