#include "cache.h"
#include "current.h"
#include "records.h"
#include "state.h"
#include "protocol/diagnostics.h"
#include "protocol/log.h"
#include "protocol/transfer.h"
#include "system/board.h"
#include "system/events.h"

#include <easyflash.h>
#include <string.h>

extern const char trace_blob_dispatch[];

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
    device.features = FEATURE_IMU | FEATURE_LED | FEATURE_SWITCH | FEATURE_TRIGGER_VIBRATION;
    strncpy(device.name, product_name, sizeof(device.name));
    config.slot = config.slot < 4 ? config.slot : 0;

    memcpy(device.serial.id, uid, sizeof(uid));
    device.serial.prefix = 0x14;
    device.serial.id[0] = 0x20;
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

static uint8_t dispatch_blob(uint16_t size, uint8_t key, uint8_t *out,
                             uint8_t capacity, uint8_t *written, uint8_t source)
{
    uint8_t id = 0;
    uint16_t chunks = 0;
    if (capacity < 5 || !size || start_blob(size, &id, &chunks))
        return 0xff;
    out[0] = id;
    out[1] = chunks;
    out[2] = chunks >> 8;
    out[3] = size;
    out[4] = size >> 8;
    *written = 5;
    trace_log(trace_blob_dispatch, source, key, id);
    return 0;
}

static uint16_t read_stored(uint8_t key, uint8_t *out, uint16_t capacity)
{
    if (!out || !capacity)
        return 0;

    size_t size;
    switch (__builtin_expect_with_probability(key, KEY_FACTORY_STICKS, 0.01)) {
    case KEY_STICKS:
        return ef_get_env_blob(stick_key, out, capacity, NULL);
    case KEY_IMU:
        return ef_get_env_blob(imu_key, out, capacity, NULL);
    case KEY_FACTORY_STICKS:
        return ef_get_env_blob(factory_stick_key, out, capacity, NULL);
    case KEY_MAPPING ... KEY_LIGHTING - 1:
    case KEY_LIGHTING ... KEY_SLOT - 1:
        size = read_blob(key, out, capacity);
        if (size)
            return size;
        return read_default(key, out, capacity);
    case KEY_SLOT:
        *out = config.slot;
        return 1;
    case KEY_AUDIO ... KEY_MODE - 1: {
        const StorageKey *entry = storage_key(key);
        if (!entry)
            return 0;
        size = ef_get_env_blob(entry->name, out, capacity, NULL);
        if (size)
            return size;
        return read_default(key, out, capacity);
    }
    case KEY_GLOBAL: {
        size = ef_get_env_blob(global_key, out, capacity, NULL);
        if (size >= sizeof(config.global))
            return sizeof(config.global);
        uint16_t len = 0;
        const void *preset = default_global(&len);
        if (!preset || !len || len > capacity)
            return 0;
        memcpy(out, preset, len);
        return len;
    }
    case KEY_MODE:
        size = ef_get_env_blob(mode_key, out, capacity, NULL);
        if (size)
            return size;
        *out = config.mode;
        return 1;
    default:
        return 0;
    }
}

/* Only the selected slot has a live copy. Stored reads accept any slot. */
static uint16_t read_live(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint8_t slot = config.slot;
    uint16_t size;
    if (!out || !capacity)
        return 0;

    switch (key) {
    case KEY_STICKS:
        if (capacity < sizeof(sticks))
            break;
        memcpy(out, &sticks, sizeof(sticks));
        return sizeof(sticks);
    case KEY_IMU:
        if (capacity < sizeof(live_gyro))
            break;
        memcpy(out, &live_gyro, sizeof(live_gyro));
        return sizeof(live_gyro);
    case KEY_LIGHTING ... KEY_SLOT - 1:
        if (key != (uint8_t)(KEY_LIGHTING + slot))
            break;
        size = lighting_size();
        if (!size || size > capacity)
            break;
        memcpy(out, lighting_data(), size);
        return size;
    case KEY_MAPPING ... KEY_LIGHTING - 1:
        if (key != (uint8_t)(KEY_MAPPING + slot))
            break;
        size = cache_size();
        if (!size || size > capacity)
            break;
        memcpy(out, cache_data(), size);
        return size;
    case KEY_AUDIO ... KEY_MODE - 1:
        if (key != (uint8_t)(KEY_AUDIO + slot) || capacity < sizeof(haptics))
            break;
        memcpy(out, &haptics, sizeof(haptics));
        return sizeof(haptics);
    case KEY_SLOT:
        *out = slot;
        return 1;
    case KEY_MODE:
        *out = config.mode;
        return 1;
    case KEY_GLOBAL:
        if (capacity < sizeof(config.global))
            break;
        memcpy(out, &config.global, sizeof(config.global));
        return sizeof(config.global);
    }
    return 0;
}

/* F, R and B identify flash records, live records and whole snapshots
 * respectively in the transfer log. The reply describes the queued blob. */
uint8_t read_settings(uint8_t op, const uint8_t *request, uint8_t size,
                      uint8_t *out, uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
    case 0x41: {
        uint16_t limit = 0;
        if (__builtin_expect_with_probability(request[3] < 3, 1, 0.49))
            return 0xfd;
        uint8_t *data = blob_buffer(&limit);
        if (!data)
            return 0xff;
        uint8_t key = request[6];
        uint16_t bytes = read_stored(key, data, limit);
        return dispatch_blob(bytes, key, out, capacity, written, 'F');
    }
    case 0x42:
        if (request[3] < 3)
            return 0xfd;
        return commit_blob(request[6]) ? 0xff : 0;
    case 0x43:
        if (request[3] < 3)
            return 0xfd;
        return abort_blob(request[6]) ? 0xff : 0;
    case 0x44:
        if (request[3] < 5)
            return 0xfd;
        return retry_blob(request[6], request[7] | request[8] << 8) ? 0xff : 0;
    case 0x46: {
        uint16_t limit = 0;
        if (__builtin_expect_with_probability(request[3] < 3, 1, 0.49))
            return 0xfd;
        uint8_t *data = blob_buffer(&limit);
        if (!data)
            return 0xff;
        uint8_t key = request[6];
        uint16_t bytes = read_live(key, data, limit);
        return dispatch_blob(bytes, key, out, capacity, written, 'R');
    }
    case 0x47: {
        uint16_t limit = 0;
        if (request[3] < 3)
            return 0xfd;
        uint8_t *data = blob_buffer(&limit);
        if (__builtin_expect(!data, 0))
            return 0xff;
        uint8_t key = request[6];
        uint16_t bytes = read_current(key, data, limit);
        return dispatch_blob(bytes, key, out, capacity, written, 'B');
    }
    default:
        return 0xfe;
    }
}
