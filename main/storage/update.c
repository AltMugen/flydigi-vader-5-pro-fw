#include "changes.h"
#include "cache.h"
#include "current.h"
#include "records.h"
#include "state.h"
#include "mapping/mapping.h"
#include "protocol/profiles.h"
#include "lighting/indication.h"

enum { NO_SAVE = UINT16_MAX };

uint16_t get_snapshot(uint8_t kind, uint8_t *out, uint16_t capacity)
{
    return read_current(kind, out, capacity);
}

static inline void queue_cached_mapping(void)
{
    if (!cache_active())
        return;
    uint8_t slot = cache_slot();
    const uint8_t *data = cache_data();
    mapping_enqueue(slot, data, cache_size());
}

uint8_t set_snapshot(uint8_t kind, const uint8_t *data, uint16_t size, uint16_t delay)
{
    if (!data || !size)
        return 1;
    if (kind == CURRENT_MAPPING) {
        if (cache_replace(data, size))
            return 1;
        queue_cached_mapping();
        cache_schedule(cache_slot(), delay);
        notify_mapping();
        return 0;
    }
    if (kind == CURRENT_LIGHTING) {
        uint8_t slot = config.slot;
        if (size > 256)
            return 1;
        set_lighting(data, size);
        post_link_ready();
        if (delay != NO_SAVE)
            schedule_write(KEY_LIGHTING + slot, data, size, delay);
        return 0;
    }
    return 1;
}
