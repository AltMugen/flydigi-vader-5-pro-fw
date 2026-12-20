#include "usb/features.h"
#include "usb/image.h"
#include "usb/regions.h"
#include <stm32f10x.h>
#include <string.h>

enum {
    /* Index into image_regions of the spare slot, the only one written. */
    BACKUP_SLOT = 1,
    /* Image bytes in one report, after a two-byte length. */
    CHUNK = 60,
    /* Activation record: a magic word, the CRC and the length of the image. */
    METADATA_SIZE = 12,
};
static struct {
    uint32_t offset;
    uint8_t busy;
    uint8_t reserved[3];
} transfer;

static uint8_t reset_device(uint8_t *data)
{
    __DSB();
    NVIC_SystemReset();
    return 0;
}

static uint8_t read_position(uint8_t *data)
{
    memcpy(data, &transfer, sizeof transfer);
    return 0;
}

static uint8_t set_position(uint8_t *data)
{
    memcpy(&transfer, data, sizeof transfer);
    return 0;
}

static uint8_t read_image(uint8_t *data)
{
    uint32_t offset = transfer.offset;
    uint16_t count = image_contains(BACKUP_SLOT, offset, CHUNK) ? CHUNK : 0;
    memcpy(data, &count, sizeof count);
    if (!count)
        return 1;
    memcpy(data + 2, (const uint8_t *)(image_regions[BACKUP_SLOT]->start + offset), CHUNK);
    transfer.offset = offset + CHUNK;
    return 0;
}

static uint8_t read_metadata(uint8_t *data)
{
    memcpy(data, (const void *)regions[0].metadata, METADATA_SIZE);
    return 0;
}

static inline uint16_t chunk_size(const uint8_t *data)
{
    uint16_t size;
    memcpy(&size, data, sizeof size);
    return size;
}

static uint8_t write_image(uint8_t *data)
{
    /* The report carries CHUNK bytes; a larger count would read past it. */
    uint16_t size = chunk_size(data);
    if (size > CHUNK)
        return 1;
    transfer.busy = 1;
    int error = image_write(BACKUP_SLOT, transfer.offset, data + 2, size);
    if (!error)
        transfer.offset += size;
    transfer.busy = 0;
    return error;
}

static uint8_t write_metadata(uint8_t *data)
{
    transfer.busy = 1;
    int error = image_metadata(BACKUP_SLOT, data, METADATA_SIZE);
    transfer.busy = 0;
    return error;
}

static uint8_t erase_image(uint8_t *data)
{
    transfer.busy = 1;
    uint32_t size;
    memcpy(&size, data, sizeof size);
    int error = image_erase(BACKUP_SLOT, transfer.offset, size);
    transfer.busy = 0;
    return error;
}

/* SET_REPORT takes reports 1 to 5 through hid_set_report_index. GET_REPORT
 * takes reports 1 to 3, the odd entries. */
HidFeature hid_features[] = {
    set_position,   read_position, /* report 1, the offset into the slot */
    write_image,    read_image,    /* report 2, one chunk at the offset */
    write_metadata, read_metadata, /* report 3, the activation record */
    erase_image,    reset_device,  /* reports 4 and 5, SET only */
};
