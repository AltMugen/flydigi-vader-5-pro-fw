#include "system/stick_filters.h"
#include "base/trace.h"
#include "input/stick_pipeline.h"
#include "storage/records.h"
#include <string.h>

/* The 7.1 global structure and 7.2 global record differ. Preserve the
 * vendor record unchanged and store only these restored options separately. */
static const char key[] = "f5.stick_filters";
static const uint8_t header[] = {'S', 'F', 1};
enum { RECORD_SIZE = sizeof header + 1 };
static uint8_t durable = STICK_FILTERS;
static bool pending, present;

static bool read_policy(uint8_t *enabled)
{
    /* One extra byte detects oversized records that would otherwise be
     * reported as a successful truncated read by read_named(). */
    uint8_t bytes[RECORD_SIZE + 1];
    uint16_t size = read_named(key, bytes, sizeof bytes);
    present = size != 0;
    if (size != RECORD_SIZE || memcmp(bytes, header, sizeof header) != 0 ||
        bytes[sizeof header] & ~STICK_FILTERS)
        return false;
    *enabled = bytes[sizeof header];
    return true;
}

void load_stick_filters(void)
{
    pending = false;
    durable = STICK_FILTERS;
    read_policy(&durable);
    stick_filters_set(durable);
}

bool set_stick_filter(uint8_t filter, bool enabled)
{
    if (filter != STICK_JITTER && filter != STICK_REBOUND)
        return false;
    uint8_t flags = stick_filters();
    flags = enabled ? flags | filter : flags & ~filter;
    stick_filters_set(flags);
    pending = flags != durable;
    return true;
}

/* Retain the old immediate live change, with deferred flash access in the
 * settings task. A failed verification restores the previously verified
 * policy, which is visible in the ordinary option read. */
static bool persist(uint8_t flags)
{
    uint8_t bytes[RECORD_SIZE], verify = STICK_FILTERS;
    memcpy(bytes, header, sizeof header);
    bytes[sizeof header] = flags;
    /* A failed write is uncertain; a later reset must still try to clear it. */
    present = true;
    return write_named(key, bytes, sizeof bytes) && read_policy(&verify) && verify == flags;
}

void save_stick_filters(void)
{
    if (!pending)
        return;
    pending = false;
    uint8_t flags = stick_filters();
    if (persist(flags))
        durable = flags;
    else {
        stick_filters_set(durable);
        trace_log("Stick filter save failed");
    }
}

void reset_stick_filters(void)
{
    pending = false;
    if (!present || persist(STICK_FILTERS))
        durable = STICK_FILTERS;
    else
        trace_log("Stick filter reset save failed");
    stick_filters_set(durable);
}
