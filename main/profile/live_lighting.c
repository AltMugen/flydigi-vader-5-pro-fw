#include "profile/live_lighting.h"
#include "lighting/presets.h"
#include <stdbool.h>
#include <string.h>

/* The selected slot's record and its length. set_lighting() and the two
 * steps of a load from flash change it. */
static struct {
    uint8_t data[LIGHTING_CAPACITY];
    uint16_t size;
} live;

static uint16_t load_default(uint8_t model)
{
    uint16_t len = 0;
    const void *preset = default_lighting(model, &len);
    if (!preset || !len || len > sizeof(live.data))
        return 0;
    memcpy(live.data, preset, len);
    return len;
}

const uint8_t *lighting_data(void)
{
    return live.data;
}

uint16_t lighting_size(void)
{
    return live.size;
}

static bool is_fallback(const void *record, uint16_t length)
{
    return record && length == sizeof(common_lighting) &&
           memcmp(record, &common_lighting, length) == 0;
}

void set_lighting(const void *record, uint16_t length, uint8_t model)
{
    uint16_t len = length > sizeof(live.data) ? sizeof(live.data) : length;
    if (is_fallback(record, length)) {
        uint16_t loaded = load_default(model);
        if (loaded) {
            live.size = loaded;
            return;
        }
    }
    memcpy(live.data, record, len);
    live.size = len;
}

uint8_t *lighting_buffer(void)
{
    return live.data;
}

void lighting_loaded(uint16_t len, uint8_t model)
{
    for (uint16_t i = 0; i < len; i++) {
        if (live.data[i]) {
            if (!is_fallback(live.data, len)) {
                live.size = len;
                return;
            }
            break;
        }
    }
    len = load_default(model);
    if (!len)
        memset(live.data, 0, sizeof(live.data));
    live.size = len;
}
