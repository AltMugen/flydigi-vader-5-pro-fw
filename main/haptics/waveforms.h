#ifndef MAIN_HAPTICS_WAVEFORMS_H
#define MAIN_HAPTICS_WAVEFORMS_H

#include <stdint.h>

/* A table of samples for a trigger motor, played at two samples per
 * millisecond. */
typedef struct {
    const uint8_t *samples;
    uint16_t length;
} Waveform;

enum { WAVEFORMS = 10 };

/* A trigger program names its waveforms by their index here. */
extern const Waveform waveforms[WAVEFORMS];

#endif
