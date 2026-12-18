#include "current.h"
#include "protocol/log.h"
#include "protocol/transfer.h"

extern const char trace_blob_dispatch[];

uint8_t dispatch_blob(uint16_t size, uint8_t key, uint8_t *out,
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
