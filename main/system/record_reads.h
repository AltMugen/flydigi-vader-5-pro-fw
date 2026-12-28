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
    CURRENT_GYRO,
#ifdef F5_DYNAMIC_LIGHTING
    CURRENT_DYNAMIC_LIGHTING = 8,
    CURRENT_DYNAMIC_REACTIONS = 9,
    CURRENT_ANIMATION = 10,
    CURRENT_LIGHT_STATUS = 11,
#endif
    CURRENT_HAPTIC_CONFIG = 12,
    CURRENT_STICK_CONFIG = 13,
    CURRENT_REBOUND_CONFIG = 14
} CurrentRecord;

/* Copies a structure out whole. Returns its size, or 0 when there is nothing
 * to read or it does not fit. */
uint16_t get_snapshot(CurrentRecord kind, uint8_t *out, uint16_t capacity);
/* Copy out the record of a RecordId and return its size, 0 as above. A stored
 * read takes the record from flash, for any slot, and falls back on the default
 * or on the mode and the slot in use. A live read knows only the selected
 * slot's records. */
uint16_t read_stored(uint8_t key, uint8_t *out, uint16_t capacity);
uint16_t read_live(uint8_t key, uint8_t *out, uint16_t capacity);

#endif
