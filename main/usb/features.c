#include "usb/features.h"
#include "base/util.h"
#include "usb/image.h"
#include "usb/regions.h"
#include <stm32f10x.h>
#include <stddef.h>
#include <string.h>

enum {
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

static bool reset_device(uint8_t *data)
{
    __DSB();
    NVIC_SystemReset();
    return true;
}

static bool read_position(uint8_t *data)
{
    memcpy(data, &transfer, sizeof transfer);
    return true;
}

static bool set_position(uint8_t *data)
{
    memcpy(&transfer, data, sizeof transfer);
    return true;
}

static bool read_image(uint8_t *data)
{
    uint32_t offset = transfer.offset;
    uint16_t count = image_contains(IMAGE_SPARE, offset, CHUNK) ? CHUNK : 0;
    memcpy(data, &count, sizeof count);
    if (!count)
        return false;
    memcpy(data + 2, (const uint8_t *)(image_regions[IMAGE_SPARE]->start + offset), CHUNK);
    transfer.offset = offset + CHUNK;
    return true;
}

static bool read_metadata(uint8_t *data)
{
    memcpy(data, (const void *)regions[SLOT_SPARE].metadata, METADATA_SIZE);
    return true;
}

static inline uint16_t chunk_size(const uint8_t *data)
{
    uint16_t size;
    memcpy(&size, data, sizeof size);
    return size;
}

static bool write_image(uint8_t *data)
{
    /* The report carries CHUNK bytes; a larger count would read past it. */
    uint16_t size = chunk_size(data);
    if (size > CHUNK)
        return false;
    transfer.busy = 1;
    bool done = image_write(IMAGE_SPARE, transfer.offset, data + 2, size);
    if (done)
        transfer.offset += size;
    transfer.busy = 0;
    return done;
}

static bool write_metadata(uint8_t *data)
{
    transfer.busy = 1;
    bool done = image_metadata(IMAGE_SPARE, data, METADATA_SIZE);
    transfer.busy = 0;
    return done;
}

static bool erase_image(uint8_t *data)
{
    transfer.busy = 1;
    uint32_t size;
    memcpy(&size, data, sizeof size);
    bool done = image_erase(IMAGE_SPARE, transfer.offset, size);
    transfer.busy = 0;
    return done;
}

enum {
    SET_POSITION,
    READ_POSITION,
    WRITE_IMAGE,
    READ_IMAGE,
    WRITE_METADATA,
    READ_METADATA,
    ERASE_IMAGE,
    RESET_DEVICE
};

/* The order is the factory image's, and tests/test_image.py holds it. */
static const HidFeature hid_features[] = {
    [SET_POSITION] = set_position,     [READ_POSITION] = read_position,
    [WRITE_IMAGE] = write_image,       [READ_IMAGE] = read_image,
    [WRITE_METADATA] = write_metadata, [READ_METADATA] = read_metadata,
    [ERASE_IMAGE] = erase_image,       [RESET_DEVICE] = reset_device,
};

/* Reports 1 to 5, in the order of their IDs. */
static const FeatureReport reports[] = {
    {SET_POSITION, READ_POSITION, POSITION_SIZE}, /* the offset into the slot */
    {WRITE_IMAGE, READ_IMAGE, CHUNK_SIZE},        /* one chunk at the offset */
    {WRITE_METADATA, READ_METADATA, RECORD_SIZE}, /* the activation record */
    {ERASE_IMAGE, NO_FEATURE, ERASE_SIZE},        /* erase from the offset on */
    {RESET_DEVICE, NO_FEATURE, RESET_SIZE},       /* restart the controller */
};

const FeatureReport *feature_report(uint8_t id)
{
    if (id < 1 || id > ARRAY_SIZE(reports))
        return NULL;
    return &reports[id - 1];
}

bool feature_run(uint8_t handler, uint8_t *data)
{
    return hid_features[handler](data);
}
