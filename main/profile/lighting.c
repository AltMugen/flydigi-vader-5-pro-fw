#include "current.h"
#include "storage/records.h"
#include "defaults.h"
#include "system/device.h"
#include <string.h>

static const DefaultLighting fallback_lighting = DEFAULT_LIGHTING;

static uint8_t data[256];
static uint16_t size;

static uint16_t load_default(void)
{
    uint16_t len = 0;
    const void *preset = default_lighting(device_info()->model, &len);
    if (!preset || !len || len > sizeof(data))
        return 0;
    memcpy(data, preset, len);
    return len;
}

const uint8_t *lighting_data(void)
{
    return data;
}

uint16_t lighting_size(void)
{
    return size;
}

static int is_fallback(const void *record, uint16_t length)
{
    return record && length == sizeof(fallback_lighting) &&
           memcmp(record, &fallback_lighting, length) == 0;
}

void set_lighting(const void *record, uint16_t length)
{
    uint16_t len = length > sizeof(data) ? sizeof(data) : length;
    if (is_fallback(record, length)) {
        uint16_t loaded = load_default();
        if (loaded) {
            size = loaded;
            return;
        }
    }
    memcpy(data, record, len);
    size = len;
}

void load_lighting(uint8_t slot)
{
    uint16_t len = read_blob(KEY_LIGHTING + slot, data, sizeof(data));
    for (uint16_t i = 0; i < len; i++) {
        if (data[i]) {
            if (!is_fallback(data, len)) {
                size = len;
                return;
            }
            break;
        }
    }
    len = load_default();
    if (!len)
        memset(data, 0, sizeof(data));
    size = len;
}
