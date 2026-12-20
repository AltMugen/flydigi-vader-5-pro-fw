#ifndef MAIN_MAPPING_VALIDATE_H
#define MAIN_MAPPING_VALIDATE_H

#include "mapping/format.h"
#include <stdbool.h>
#include <stdint.h>

/* A blob that check_blob() accepted, and where its layers lie. Only
 * check_blob() fills one, and the loader takes nothing else: the records
 * it reads have been measured against the end of the blob, and their counts
 * against what an expanded layer holds. The blob is not copied. */
typedef struct {
    const uint8_t *data;
    uint32_t size;
    /* All four bytes of the header's version, which the loader walks the
     * layers by. The checks of check_config() look at the low one. */
    uint32_t version;
    uint8_t layer_count;                    /* as the header gives it, 0 to 4 */
    const uint8_t *layers[XMUL_MAX_LAYERS]; /* NULL past layer_count */
    uint32_t end; /* offset past the last layer, where the motion mappings start */
} CheckedMapping;

bool check_blob(const uint8_t *data, uint32_t size, CheckedMapping *checked);

/* The steps of check_blob(): the header and, for the last version, every
 * action and reference. */
bool check_config(const uint8_t *data, uint32_t size);
bool validate_actions(const uint8_t *data, uint32_t size);

#endif
