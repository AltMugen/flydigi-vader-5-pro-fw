#ifndef MAIN_RECORD_READS_H
#define MAIN_RECORD_READS_H

#include <stdint.h>

/* What the host can read back: whole live structures, single records as
 * they are in use, and single records as flash holds them. */

/* A structure as it is in use. The host names one by this number. */
typedef enum {
    CURRENT_LINK,
    CURRENT_SETTINGS,
    CURRENT_DEVICE,
    CURRENT_STICKS,
    CURRENT_LIGHTING,
    CURRENT_MAPPING,
    CURRENT_HAPTICS,
    CURRENT_GYRO
} CurrentRecord;

/* Copies a structure out whole. Returns its size, or 0 when there is nothing
 * to read or it does not fit. */
uint16_t get_snapshot(CurrentRecord kind, uint8_t *out, uint16_t capacity);

#endif
