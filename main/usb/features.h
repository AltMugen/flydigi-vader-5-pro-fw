#ifndef MAIN_USB_FEATURES_H
#define MAIN_USB_FEATURES_H

#include <stdbool.h>
#include <stdint.h>

/* Bytes in each feature report after its ID. */
enum { POSITION_SIZE = 8, CHUNK_SIZE = 62, RECORD_SIZE = 12, ERASE_SIZE = 4, RESET_SIZE = 4 };

/* Carries out one direction of a feature report on the bytes after its ID and
 * returns whether it could. The host is not told: it reads the position or
 * the image back. */
typedef bool (*HidFeature)(uint8_t *data);

/* A report that the host only sends has this in place of a get handler. */
enum { NO_FEATURE = 0xff };

/* One feature report: the handlers that take it from the host and that fill
 * it in for the host, and the bytes after its ID. */
typedef struct {
    uint8_t set, get, size;
} FeatureReport;

/* The report with this ID, or NULL when the loader has none. */
const FeatureReport *feature_report(uint8_t id);
/* Runs the handler that a FeatureReport names in set or get, which must not be
 * NO_FEATURE, on the bytes after the report's ID. */
bool feature_run(uint8_t handler, uint8_t *data);

#endif
