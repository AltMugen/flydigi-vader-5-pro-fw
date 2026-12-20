#ifndef MAIN_PROFILE_RECORDS_H
#define MAIN_PROFILE_RECORDS_H

#include <stdint.h>

/* What the three functions below return. The negative values are the ones
 * the factory image used, so two of them mean different things on loading
 * and on saving. */
typedef enum {
    RECORD_OK = 0,
    RECORD_DEFAULT = 1,            /* load: nothing usable is stored, out holds the default */
    RECORD_UNKNOWN = -1,           /* no such record, or no buffer to load into */
    RECORD_WRITE_FAILED = -2,      /* save */
    RECORD_NOT_LOADED = -3,        /* load: not read through here, or the wrong size */
    RECORD_EMPTY_CALIBRATION = -3, /* save: a calibration without data */
    RECORD_NOT_SAVED = -4,         /* save: mappings have a storage path of their own */
    RECORD_EMPTY_LIGHTING = -4,    /* save: a lighting record without data */
    RECORD_LIGHTING_FAILED = -5,   /* save: the write of a lighting record failed */
    RECORD_INVALID = -6,           /* save: no data, the wrong size or not a saved record */
} RecordStatus;

/* Each returns a RecordStatus. reset_record() writes the default into out. */
int reset_record(uint8_t index, void *out, uint16_t size);
int load_record(uint8_t index, void *out, uint16_t size);
int save_record(uint8_t index, const void *data, uint16_t size);

#endif
