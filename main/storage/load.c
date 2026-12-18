#include "changes.h"
#include "records.h"
#include "state.h"
#include "protocol/modes.h"
#include "system/board.h"
#include "system/pairing.h"
#include <string.h>

uint8_t saved_targets[8];
uint8_t mapping_pending, mapping_failed;

static int read_setting(uint8_t key, void *data, uint16_t size)
{
    if (!manager.loading)
        return -1;
    const StorageKey *entry = storage_key(key);
    if (!entry || entry->size != size)
        return -1;
    return load_record(key, data, size);
}

static int boot_mode(void)
{
    uint8_t mode = 1;
    read_setting(KEY_MODE, &mode, sizeof(mode));
    mode = normalize_mode(mode);
    uint8_t preferred = mode;
    return mode_for_switch(read_mode_switch(), preferred);
}

static uint8_t boot_slot(void)
{
    uint8_t slot = 0;
    read_setting(KEY_SLOT, &slot, sizeof(slot));
    return slot;
}

static int stick_resolution(int value)
{
    switch (value) {
    case 1: return 8;
    case 2: return 10;
    case 3:
    case 4:
    case 5: return 12;
    case 7: return 11;
    case 6: return 9;
    default: return value >= 8 && value <= 12 ? value : 10;
    }
}

void load_settings(void)
{
    memset(&manager, 0, sizeof(manager));
    manager.loading = 1;
    mapping_pending = 1;
    memset(saved_targets, 0xff, sizeof(saved_targets));
    link.battery_step = 5;

    /* The one-byte fill keeps the switch result as an int until the store. */
    memset(&config.mode, boot_mode(), sizeof(config.mode));
    config.slot = boot_slot();

    read_setting(KEY_GLOBAL, &config.global, sizeof(config.global));
    uint8_t old = config.global.stick_bits;
    int bits = stick_resolution(old);
    config.global.stick_bits = bits;
    if (old != bits)
        save_record(KEY_GLOBAL, &config.global, sizeof(config.global));
    load_calibration();

    if (config.slot >= 4)
        config.slot = 0;
    uint8_t key = KEY_AUDIO + config.slot;
    if (read_setting(key, &haptics, sizeof(haptics)) || haptics.version != 2)
        reset_record(key, &haptics, sizeof(haptics));
    init_pairing();
    pairing_start();
}
