#ifndef MAIN_TRANSFER_H
#define MAIN_TRANSFER_H

#include <stdbool.h>
#include <stdint.h>

/* Why a call was refused. transfer_start() answers with the first two names of
 * a value, the calls on a running transfer with the others. */
typedef enum {
    TRANSFER_OK = 0,
    TRANSFER_BUSY = 1,     /* a transfer is running already */
    TRANSFER_NONE = 1,     /* no transfer is running */
    TRANSFER_BAD_SIZE = 2, /* nothing to send, or more than the buffer holds */
    TRANSFER_WRONG_ID = 2, /* the running transfer has another ID */
    TRANSFER_BAD_CHUNK = 3 /* the transfer has no chunk of that number */
} TransferStatus;

uint8_t *transfer_buffer(uint16_t *capacity);
TransferStatus transfer_start(uint16_t size, uint8_t *id, uint16_t *chunks);
TransferStatus transfer_retry(uint8_t id, uint16_t chunk);
TransferStatus transfer_abort(uint8_t id);
TransferStatus transfer_commit(uint8_t id);
bool transfer_active(void);
uint8_t transfer_poll(uint8_t *frame, uint8_t capacity);
void transfer_tick(void);

#endif
