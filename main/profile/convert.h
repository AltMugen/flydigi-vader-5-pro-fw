#ifndef MAIN_PROFILE_CONVERT_H
#define MAIN_PROFILE_CONVERT_H

#include <stdint.h>

/* What convert_mapping() made of a payload. */
typedef enum {
    CONVERT_UNCHANGED = 0,  /* nothing to upgrade; *written is the length given */
    CONVERT_UPGRADED = 1,   /* XMUL 10 is in out; *written is its length */
    CONVERT_MALFORMED = -1, /* not a well-formed XMUL payload */
    CONVERT_BAD_GYRO = -2,  /* the legacy gyro record has no XMUL 10 form */
    CONVERT_NO_ROOM = -3,   /* the upgraded payload exceeds the capacity */
} ConvertResult;

/* Upgrades an XMUL 6 to 9 payload that maps tilt to a stick. out may be NULL
 * to measure, or source to convert in place. */
ConvertResult convert_mapping(const uint8_t *source, unsigned length, uint8_t *out,
                              unsigned capacity, unsigned *written);

#endif
