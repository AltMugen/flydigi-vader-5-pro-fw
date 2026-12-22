#include "system/device.h"
#include "storage/keys.h"
#include "system/settings.h"
#include "base/bytes.h"
#include "driver/hardware.h"
#include "driver/reset.h"
#include "storage/records.h"
#include <string.h>

const char product_name[] = "F5";

static struct {
    DeviceInfo info;
    /* The change of model a factory command asked for, and how far its write
     * to flash has come. */
    ModelChange change;
} device;

const DeviceInfo *device_info(void)
{
    return &device.info;
}

void set_board_version(const uint8_t version[2])
{
    memcpy(device.info.board_version, version, sizeof device.info.board_version);
}

void set_radio_version(const uint8_t version[2])
{
    memcpy(device.info.radio_version, version, sizeof device.info.radio_version);
}

void request_model(uint8_t model)
{
    if (device.change.state != ID_QUEUED && device.change.state != ID_WRITING) {
        device.change.state = ID_QUEUED;
        device.change.requested = model;
        device.change.model = device.info.model;
    }
}

const ModelChange *model_change(void)
{
    return &device.change;
}

bool model_pending(void)
{
    return device.change.state == ID_QUEUED || device.change.state == ID_WRITING;
}

/* What this firmware reports about itself. */
enum {
    VADER_5_PRO = 0x82,    /* the model when flash names none */
    MAIN_VERSION = 0x7228, /* 7.2.2.8 as packed BCD */
    /* The serial number is the chip's unique ID behind a prefix byte, with its
     * first byte replaced. Other Flydigi models have the same two values; what
     * they stand for is not known. */
    SERIAL_PREFIX = 0x14,
    SERIAL_FIRST_BYTE = 0x20
};

/* Sent in the device information reply. What the three numbers count is not
 * known. */
static const uint8_t device_revision[3] = {5, 4, 1};

void device_init(void)
{
    memset(&device.info, 0, sizeof(device.info));

    {
        uint8_t model = 0;
        device.info.model = VADER_5_PRO;
        if (read_named(DEVICE_ID_KEY, &model, 1) != 1 || !model || model == 0xff)
            model = VADER_5_PRO;
        device.info.model = model;
    }

    uint32_t uid[3];
    read_uid(uid);
    memcpy(device.info.uid, uid, sizeof(uid));

    /* Nothing uses the reason, but reading it clears the wake and reset flags. */
    (void)reset_reason();

    put_le16(device.info.main_version, MAIN_VERSION);
    memcpy(device.info.revision, device_revision, sizeof(device.info.revision));
    device.info.features = FEATURE_IMU | FEATURE_LED | FEATURE_SWITCH | FEATURE_TRIGGER_VIBRATION;
    strncpy(device.info.name, product_name, sizeof(device.info.name));
    settings_clamp_slot();

    memcpy(device.info.serial.id, uid, sizeof(uid));
    device.info.serial.prefix = SERIAL_PREFIX;
    device.info.serial.id[0] = SERIAL_FIRST_BYTE;
}

static void write_model(void)
{
    uint8_t model = 0;
    if (device.change.state == ID_QUEUED)
        device.change.state = ID_WRITING;
    if (device.change.state != ID_WRITING)
        return;

    if (!write_named(DEVICE_ID_KEY, &device.change.requested, 1)) {
        device.change.state = ID_FAILED;
        device.change.model = device.info.model;
        return;
    }
    if (read_named(DEVICE_ID_KEY, &model, 1) != 1 || model != device.change.requested) {
        device.change.state = ID_FAILED;
        device.change.model = device.info.model;
        return;
    }
    device.info.model = model;
    device.change.model = model;
    device.change.state = ID_SAVED;
}

/* One pass of the device task: the model is written if a change of it is
 * waiting, then the settings do their work. */
void device_update(Inputs *inputs)
{
    write_model();
    settings_update(inputs);
}
