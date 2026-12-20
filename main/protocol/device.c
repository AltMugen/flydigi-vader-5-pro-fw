#include "command.h"
#include "log.h"
#include "system/device.h"
#include "system/status.h"
#include "mapping/patch.h"
#include "system/power.h"
#include <string.h>
#include <stddef.h>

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
    build_reply(CMD_PRODUCT, 0, info, sizeof(info), reply);
    return REPORT_SIZE;
}

static int get_serial(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    const DeviceInfo *device = device_info();
    uint8_t serial[sizeof(device->serial)];
    memcpy(serial, &device->serial, sizeof(serial));
    build_reply(CMD_SERIAL, 0, serial, sizeof(serial), reply);
    return REPORT_SIZE;
}

static int get_protocol_versions(uint8_t cmd, const uint8_t *payload, uint8_t size, uint8_t *reply)
{
    enum { GLOBAL_VERSION = 22, LIGHTING_VERSION = 10 };
    uint8_t versions[6];
    MappingInfo info;
    memset(versions, 0, sizeof(versions));
    mapping_build_info(&info);
    uint16_t version = info.major * 100 + info.minor;
    versions[0] = GLOBAL_VERSION;
    versions[1] = 0;
    versions[2] = version;
    versions[3] = version >> 8;
    versions[4] = LIGHTING_VERSION;
    versions[5] = 0;
    build_reply(CMD_PROTOCOL_VERSIONS, 0, versions, sizeof(versions), reply);
    return REPORT_SIZE;
}

static uint8_t connection_type(void)
{
    uint8_t transport = link_state()->transport;
    if (!transport)
        return 0;
    return transport == TRANSPORT_INJECTED ? 2 : 1;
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
    link_state(); /* The release samples the link twice before reading battery state. */
    info[1] = connection_type();
    info[6] = (link_state()->battery_step & 31) | (link_state()->charging << 5);
    info[7] = (device->revision[0] & 15) | (device->revision[1] << 4);
    info[8] = device->revision[2];
    put_version(info + 10, device->main_version);
    put_version(info + 14, device->board_version);
    put_version(info + 18, device->aux_version);
    put_version(info + 22, device->radio_version);
    info[24] = device->features;

    int16_t radio = (int16_t)read_version(device->radio_version);
    int tl = on_dongle(link_state()->mode);
    const char *chip = NULL;
    uint16_t minimum = 0;
    if (!tl) {
        if (radio > 0 && radio < 0x0102) {
            chip = "JL";
            minimum = 0x0102;
        }
    } else if (radio > 0 && radio < 0x1038) {
        chip = "TL";
        minimum = 0x1038;
    }
    if (chip)
        trace_log("VER WARN %s %04X<min%04X", chip, radio, minimum);
    build_reply(CMD_DEVICE_INFO, 0, info, sizeof(info), reply);
    return REPORT_SIZE;
}

void register_device_commands(void)
{
    register_command(CMD_DEVICE_INFO, get_versions);
    register_command(CMD_SERIAL, get_serial);
    register_command(CMD_PROTOCOL_VERSIONS, get_protocol_versions);
    register_command(CMD_PRODUCT, get_product);
}

static int power_off(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    build_reply(CMD_POWER_OFF, 0, NULL, 0, reply);
    request_power_off();
    return REPORT_SIZE;
}

static int reboot(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    build_reply(CMD_REBOOT, 0, NULL, 0, reply);
    request_reboot();
    return REPORT_SIZE;
}

static int service_sequence(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!data || size != 1) {
        build_reply(CMD_SERVICE, 2, NULL, 0, reply);
        return REPORT_SIZE;
    }
    if (!request_service(data[0])) {
        build_reply(CMD_SERVICE, 1, NULL, 0, reply);
        return REPORT_SIZE;
    }
    build_reply(CMD_SERVICE, 0, NULL, 0, reply);
    return REPORT_SIZE;
}

void register_power_commands(void)
{
    register_command(CMD_REBOOT, reboot);
    register_command(CMD_POWER_OFF, power_off);
    register_command(CMD_SERVICE, service_sequence);
}
