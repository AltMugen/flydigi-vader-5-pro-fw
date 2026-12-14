#ifndef F5_REPORT_CACHE_H
#define F5_REPORT_CACHE_H

#include "protocol.h"

/* Both applications suppress duplicate radio commands until the cache expires.
 * The caller owns the timeout and the last accepted report. */
static inline int update_report_cache(u8 *cache, u8 *length, const u8 *report, u8 n)
{
    if (n != *length) {
        *length = n;
        for (u8 i = 0; i < n; i++)
            cache[i] = report[i];
        return 1;
    }

    /* The equal-length path also stores the length before comparing bytes. */
    *length = n;
    int changed = 0;
    for (u8 i = 0; i < n; i++) {
        if (report[i] != cache[i]) {
            cache[i] = report[i];
            changed = 1;
        }
    }
    return changed;
}

#endif
