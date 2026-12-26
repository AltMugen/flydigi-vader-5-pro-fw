#ifndef MAIN_RECORDS_H
#define MAIN_RECORDS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    KEY_STICKS = 1,
    KEY_IMU,
    KEY_MAPPING = 3,
    KEY_LIGHTING = 12,
    KEY_SLOT = 21,
    KEY_AUDIO = 22,
    KEY_MODE = 30,
    KEY_GLOBAL,
    KEY_FACTORY_STICKS
} RecordId;

/* Finds the records in flash and formats the area when it holds none. Comes
 * before any other call here. */
void storage_init(void);
#ifdef F5_DYNAMIC_LIGHTING
/* Whether the EasyFlash environment initialized successfully. */
bool storage_ready(void);

/* Exact-size named blob read for opt-in records. EMPTY means the key is
 * absent; ERROR means storage is not ready, cannot be read, or holds a blob
 * whose length is not `size`. */
typedef enum {
    STORAGE_BLOB_OK = 0,
    STORAGE_BLOB_EMPTY,
    STORAGE_BLOB_ERROR,
} StorageBlobResult;
StorageBlobResult read_named_blob(const char *name, void *out, uint16_t size);
#endif

/* Records kept under a name of their own, outside the numbered table: the
 * calibration and the model. read_named() returns the stored size. */
uint16_t read_named(const char *name, void *out, uint16_t capacity);
bool write_named(const char *name, const void *data, uint16_t size);

/* The head of a mapping record is its length and CRC. storage_init() reads
 * the heads of the first BLOB_HEAD_SLOTS mappings, and write_blob() and
 * delete_blob() keep them current, so a read_blob() of exactly BLOB_HEAD_SIZE
 * bytes of one of them does not touch flash. */
enum { BLOB_HEAD_SIZE = 4, BLOB_HEAD_SLOTS = 4 };

uint16_t read_blob(uint8_t index, void *out, uint16_t capacity);
/* False when the index names no record or flash refuses the change. */
bool write_blob(uint8_t index, const void *data, uint16_t size);
bool delete_blob(uint8_t index);

#endif
