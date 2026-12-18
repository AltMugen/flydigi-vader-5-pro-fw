#ifndef MAIN_TRANSFER_H
#define MAIN_TRANSFER_H

#include <stdint.h>

uint8_t *blob_buffer(uint16_t *capacity);
uint8_t start_blob(uint16_t size, uint8_t *id, uint16_t *chunks);
uint8_t retry_blob(uint8_t id, uint16_t chunk);
uint8_t abort_blob(uint8_t id);
uint8_t commit_blob(uint8_t id);
void release_blob(const void *data);

uint8_t *transfer_buffer(uint16_t *capacity);
uint8_t transfer_start(uint16_t size, uint8_t *id, uint16_t *chunks);
uint8_t transfer_retry(uint8_t id, uint16_t chunk);
uint8_t transfer_abort(uint8_t id);
uint8_t transfer_commit(uint8_t id);
uint8_t transfer_active(void);
uint8_t transfer_poll(uint8_t *frame, uint8_t capacity);
void transfer_tick(void);
void release_buffer(const void *data);

#endif
