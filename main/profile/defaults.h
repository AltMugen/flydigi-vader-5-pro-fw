#ifndef MAIN_PROFILE_DEFAULTS_H
#define MAIN_PROFILE_DEFAULTS_H

#include <stdint.h>

/* The factory value of a record. Each stores the record's length through
 * size unless size is NULL. default_global() returns a GlobalConfig. */
const void *default_mapping(uint16_t *size);
const void *default_global(uint16_t *size);
const void *default_mode(uint16_t *size);
const void *default_slot(uint16_t *size);
const void *default_audio(uint16_t *size);

#endif
