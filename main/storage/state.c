#include "state.h"
#include "keys.h"
#include "current.h"
#include "cache.h"
#include "system/board.h"
#include "system/events.h"

#include <easyflash.h>
#include <string.h>

extern const char product_name[3];

LinkState link;
Settings config;
DeviceInfo device;
HapticProfile haptics;
StickRecord sticks;
GyroRecord gyro, live_gyro;
ModelChange model_request;

void load_calibration(void)
{
    if (ef_get_env_blob(stick_key, &sticks, sizeof(sticks), NULL) != sizeof(sticks) &&
        ef_get_env_blob(factory_stick_key, &sticks, sizeof(sticks), NULL) != sizeof(sticks))
        memset(&sticks, 0, sizeof(sticks));

    if (ef_get_env_blob(imu_key, &gyro, sizeof(gyro), NULL) != sizeof(gyro))
        memset(&gyro, 0, sizeof(gyro));
    live_gyro = gyro;
}

void set_link_mode(uint8_t mode)
{
    link.mode = mode;
    status_mode(mode);
}

void set_transport(uint8_t transport)
{
    link.transport = transport & 15;
    status_transport(link.transport);
}

void set_link(uint8_t state)
{
    link.link = state;
    status_link(state);
}

LinkState *link_state(void)
{
    return &link;
}

Settings *settings(void)
{
    return &config;
}

DeviceInfo *device_info(void)
{
    return &device;
}

void set_resume_flag(uint8_t startup)
{
    LinkState next = link;
    next.startup = startup;
    link = next;
}

void request_model(uint8_t model)
{
    if (model_request.state != ID_QUEUED && model_request.state != ID_WRITING) {
        model_request.state = ID_QUEUED;
        model_request.requested = model;
        model_request.model = device.model;
    }
}

const ModelChange *model_change(void)
{
    return &model_request;
}

uint8_t model_pending(void)
{
    return model_request.state == ID_QUEUED || model_request.state == ID_WRITING;
}

void device_init(void)
{
    enum { VADER_5_PRO = 0x82 };
    memset(&device, 0, sizeof(device));
    int hardware = board_pin_status();

    {
        uint8_t model = 0;
        device.model = VADER_5_PRO;
        if (ef_get_env_blob(device_id_key, &model, 1, NULL) != 1 || !model || model == 0xff)
            model = VADER_5_PRO;
        device.model = model;
    }

    uint32_t uid[3];
    read_uid(uid);
    memcpy(device.uid, uid, sizeof(uid));
    if (reset_reason() == RESET_WAKE)
        record_event(6, 0, 0);

    device.main_version[0] = 0x28;
    device.main_version[1] = 0x72;
    device.hardware = hardware;
    device.revision[0] = 5;
    device.revision[1] = 4;
    device.revision[2] = 1;
    device.revision[3] = 0x27;
    strncpy(device.name, product_name, sizeof(device.name));
    config.slot = config.slot < 4 ? config.slot : 0;

    memcpy(device.serial, uid, sizeof(uid));
    device.name_size = sizeof(device.name);
    device.serial[0] = ' ';
}

const HapticProfile *haptic_profile(void)
{
    return &haptics;
}

const StickRecord *stick_record(void)
{
    return &sticks;
}

const GyroRecord *gyro_record(void)
{
    return &gyro;
}

void publish_gyro(const GyroRecord *record)
{
    if (record)
        memcpy(&live_gyro, record, sizeof(live_gyro));
}

uint16_t read_current(uint8_t kind, uint8_t *out, uint16_t capacity)
{
    uint16_t size;
    if (!out || !capacity)
        return 0;

    switch (kind) {
    case CURRENT_LINK:
        if (capacity < sizeof(link))
            break;
        memcpy(out, &link, sizeof(link));
        return sizeof(link);
    case CURRENT_SETTINGS:
        if (capacity < sizeof(config))
            break;
        memcpy(out, &config, sizeof(config));
        return sizeof(config);
    case CURRENT_DEVICE:
        if (capacity < sizeof(device))
            break;
        memcpy(out, &device, sizeof(device));
        return sizeof(device);
    case CURRENT_STICKS:
        if (capacity < sizeof(sticks))
            break;
        memcpy(out, &sticks, sizeof(sticks));
        return sizeof(sticks);
    case CURRENT_LIGHTING:
        size = lighting_size();
        if (!size || capacity < size)
            break;
        memcpy(out, lighting_data(), size);
        return size;
    case CURRENT_MAPPING:
        size = cache_size();
        if (!size || capacity < size)
            break;
        memcpy(out, cache_data(), size);
        return size;
    case CURRENT_HAPTICS:
        if (capacity < 2 * sizeof(haptics))
            break;
        memcpy(out, &haptics, sizeof(haptics));
        memcpy(out + sizeof(haptics), haptic_overrides(), sizeof(haptics));
        return 2 * sizeof(haptics);
    case CURRENT_GYRO:
        if (capacity < sizeof(live_gyro))
            break;
        memcpy(out, &live_gyro, sizeof(live_gyro));
        return sizeof(live_gyro);
    }
    return 0;
}
