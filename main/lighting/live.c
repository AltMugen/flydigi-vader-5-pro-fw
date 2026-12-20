#include "record.h"
#include <string.h>

static const DefaultLighting fallback_lighting = DEFAULT_LIGHTING;

static uint8_t data[LIGHTING_CAPACITY];
static uint16_t size;

static uint16_t load_default(uint8_t model)
{
    uint16_t len = 0;
    const void *preset = default_lighting(model, &len);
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

void set_lighting(const void *record, uint16_t length, uint8_t model)
{
    uint16_t len = length > sizeof(data) ? sizeof(data) : length;
    if (is_fallback(record, length)) {
        uint16_t loaded = load_default(model);
        if (loaded) {
            size = loaded;
            return;
        }
    }
    memcpy(data, record, len);
    size = len;
}

uint8_t *lighting_buffer(void)
{
    return data;
}

void lighting_loaded(uint16_t len, uint8_t model)
{
    for (uint16_t i = 0; i < len; i++) {
        if (data[i]) {
            if (!is_fallback(data, len)) {
                size = len;
                return;
            }
            break;
        }
    }
    len = load_default(model);
    if (!len)
        memset(data, 0, sizeof(data));
    size = len;
}
