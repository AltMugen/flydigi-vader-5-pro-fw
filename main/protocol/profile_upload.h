#ifndef MAIN_PROFILE_UPLOAD_H
#define MAIN_PROFILE_UPLOAD_H

#include "mapping/format.h"
#include "system/record_reads.h"
#include <stdbool.h>
#include <stdint.h>

/* 7.2.2.8 keeps the zero-initialized transfer buffers above the stack: the
 * upload here and the read cache in profiles.c. */
#define PROFILE_BUFFER __attribute__((section(".profiles")))

typedef enum { UPLOAD_IDLE, UPLOAD_FULL, UPLOAD_DELTA } UploadMode;

/* How a host names a block without sending it. */
typedef struct {
    uint16_t size;
    uint32_t crc; /* crc32() of the whole block */
} BlockDigest;

/* The block a host is sending. Full uploads can arrive out of order. In delta
 * mode the buffer starts with the current mapping, then each splice edits it
 * in place. A begin sets every field; the others mean something only while
 * mode is not UPLOAD_IDLE. */
typedef struct {
    uint8_t data[MAPPING_CAPACITY];
    UploadMode mode;
    CurrentRecord kind;
    uint16_t used;        /* full: the highest byte written so far; delta: the current length */
    BlockDigest expected; /* what the host said the finished block will be */
} Upload;

const Upload *profile_upload(void);

/* Each of these returns whether it was done. One that was not drops the
 * transfer in progress. */

/* Starts a transfer that sends the whole lighting or mapping block in pieces. */
bool profile_upload_begin(CurrentRecord kind, BlockDigest expected);
/* Pieces may come in any order, and none may reach past the expected size. */
bool profile_upload_write(uint16_t offset, const uint8_t *bytes, uint8_t count);
/* Starts a transfer that edits the current mapping in place. The host names
 * the block it started from, and the transfer is turned down when the
 * controller holds something else. held is what it holds, or zero when the
 * request was turned down before the block was read. */
bool profile_upload_begin_delta(CurrentRecord kind, BlockDigest base, BlockDigest expected,
                                BlockDigest *held);
/* Puts count new bytes in place of remove bytes at offset. */
bool profile_upload_splice(uint16_t offset, uint16_t remove, const uint8_t *bytes, uint8_t count);
/* The host repeats the digest it announced. The block is applied only when
 * that also matches held, what the buffer holds now, and the record takes it. */
bool profile_upload_commit(BlockDigest announced, BlockDigest *held);
void profile_upload_abort(void);

#endif
