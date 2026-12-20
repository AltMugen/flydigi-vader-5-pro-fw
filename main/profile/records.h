#ifndef MAIN_PROFILE_RECORDS_H
#define MAIN_PROFILE_RECORDS_H

#include <stdint.h>

/* load_record() returns 0 for a stored record and 1 after falling back to
 * the default; reset_record() writes the default into out. */
int reset_record(uint8_t index, void *out, uint16_t size);
int load_record(uint8_t index, void *out, uint16_t size);
int save_record(uint8_t index, const void *data, uint16_t size);

#endif
