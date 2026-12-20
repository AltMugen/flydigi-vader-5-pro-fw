#include "profile/records.h"
#include "profile/cache.h"
#include "system/change_queue.h"
#include "system/local_edit.h"
#include "profile/current.h"
#include "storage/records.h"
#include "haptics/profile.h"
#include "lighting/record.h"
#include "haptics/pulse.h"
#include "haptics/units.h"
#include "input/calibration.h"
#include "display/indication.h"
#include "mapping/mapping.h"
#include "mapping/xmul.h"
#include "protocol/diagnostics.h"
#include "protocol/events.h"
#include "base/bytes.h"
#include "base/trace.h"
#include "protocol/modes.h"
#include "protocol/profiles.h"
#include "protocol/signals.h"
#include "protocol/transfer.h"
#include "driver/board.h"
#include "system/device.h"
#include "pairing.h"
#include "system/reboot.h"
#include "scheduler.h"
#include "system/live_records.h"
#include "system/settings.h"
#include "status.h"
#include "system/modes.h"
#include "system/write_queue.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

const char global_key[] = "sys.gcfg";
const char mode_key[] = "sys.mode";

/* Set while load_settings() reads the records it starts from. */
static bool loading;

/* What a command has asked for and settings_update() does on its next pass. */
static uint8_t save_type, save_key, save_pending;
static uint8_t reset_mask, reset_pending;

static Settings config;

static bool mapping_pending, mapping_failed;

/* During startup the record loader runs synchronously. */
static int read_setting(uint8_t key, void *data, uint16_t size)
{
    if (!loading)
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

/* Older settings encode the resolution as a preset index. */
static int stick_resolution(int value)
{
    switch (value) {
        case 1:
            return 8;
        case 2:
            return 10;
        case 3:
        case 4:
        case 5:
            return 12;
        case 7:
            return 11;
        case 6:
            return 9;
        default:
            return value >= 8 && value <= 12 ? value : 10;
    }
}

void load_settings(void)
{
    change_queue_init();
    write_queue_init();
    loading = true;
    mapping_pending = true;
    local_edit_init();
    status_battery_step(5);

    config.mode = boot_mode();
    config.slot = boot_slot();

    read_setting(KEY_GLOBAL, &config.global, sizeof(config.global));
    uint8_t old = config.global.stick_bits;
    int bits = stick_resolution(old);
    config.global.stick_bits = bits;
    if (old != bits)
        save_record(KEY_GLOBAL, &config.global, sizeof(config.global));
    load_calibration();

    settings_clamp_slot();
    load_haptics(config.slot);
    init_pairing();
}

const Settings *settings(void)
{
    return &config;
}

void settings_set_mode(uint8_t mode)
{
    config.mode = mode;
}

void settings_set_slot(uint8_t slot)
{
    config.slot = slot;
}

void settings_set_global(const void *data, uint16_t size)
{
    memcpy(&config.global, data, size);
}

void settings_clamp_slot(void)
{
    if (config.slot >= SLOT_COUNT)
        config.slot = 0;
}

static void reset_slot_records(uint8_t slot)
{
    uint8_t mapping = KEY_MAPPING + slot;
    uint8_t lighting = KEY_LIGHTING + slot;
    uint8_t audio = KEY_AUDIO + slot;
    cache_cancel(slot);
    write_queue_cancel(lighting);
    write_queue_cancel(audio);
    delete_blob(mapping);
    delete_blob(lighting);
    delete_blob(audio);
}

/* Flash has records for four profile slots beyond the ones the user can
 * select. Only the pairing reset clears those too. */
enum { STORED_SLOTS = 8 };

/* What a reset request covers, worked out from its ResetMask. */
typedef struct {
    bool valid;           /* the mask names something */
    bool global;          /* the global settings go back to their defaults */
    bool calibration;     /* the stick and gyro calibration is deleted */
    bool mode;            /* the connection mode goes back to the dongle */
    bool selection;       /* the first slot becomes the selected one */
    bool pairing;         /* every mode asks to be paired again */
    uint8_t first, count; /* the slots whose records are deleted */
} ResetScope;

static ResetScope reset_scope(uint8_t mask)
{
    ResetScope scope = {.valid = true};
    if (mask >= RESET_WITH_PAIRING) {
        scope.global = true;
        scope.selection = true;
        scope.count = SLOT_COUNT;
        if (mask == RESET_WITH_CALIBRATION) {
            scope.calibration = true;
            scope.mode = true;
        } else if (mask == RESET_WITH_PAIRING) {
            scope.pairing = true;
            scope.mode = true;
            scope.count = STORED_SLOTS;
        }
    } else if (mask == RESET_GLOBAL) {
        scope.global = true;
    } else if (mask < SLOT_COUNT) {
        scope.first = mask;
        scope.count = 1;
    } else {
        scope.valid = false;
    }
    return scope;
}

/* Deletes the records the mask names and loads the selected slot again. The
 * mode, the selected slot and the pairings are left to reset_settings(). */
void reset_records(uint8_t mask)
{
    ResetScope scope = reset_scope(mask);
    if (!scope.valid)
        return;

    if (scope.global) {
        write_queue_cancel(KEY_GLOBAL);
        delete_blob(KEY_GLOBAL);
        reset_record(KEY_GLOBAL, &config.global, sizeof(config.global));
    }
    for (uint8_t i = 0; i < scope.count; ++i)
        reset_slot_records(scope.first + i);
    if (scope.calibration) {
        write_queue_cancel(KEY_STICKS);
        write_queue_cancel(KEY_IMU);
        delete_blob(KEY_STICKS);
        delete_blob(KEY_IMU);
        load_calibration();
    }

    settings_clamp_slot();
    uint8_t slot = config.slot;
    cache_invalidate();
    cache_select(slot);
    load_lighting(slot);
    load_haptics(slot);
    refresh_haptics(0xff);
}

static void flush_changes(void)
{
    write_queue_flush();
    if (cache_dirty())
        cache_schedule(cache_slot(), 0);
}

static void load_initial_profile(void)
{
    uint8_t slot = config.slot;
    int result = cache_load(slot);
    if (!result) {
        enqueue_mapping();
        load_lighting(slot);
        post_link_ready();
        mapping_pending = false;
    } else if (!mapping_failed) {
        mapping_failed = true;
        trace_log("mbx F MapLdFail sl%u rc%d", slot, result);
    }
}

/* Flush the outgoing slot before reusing the live buffers. */
static void select_slot(uint8_t source, uint8_t slot)
{
    trace_log("mbx F Slot p%u s%u", source, slot);
    if (slot >= SLOT_COUNT) {
        trace_log("mbx F SlotErr range");
        return;
    }
    flush_changes();
    if (cache_load(slot)) {
        trace_log("mbx F SlotErr load");
        return;
    }
    enqueue_mapping();
    config.slot = slot;
    notify_mapping();
    schedule_write(KEY_SLOT, &config.slot, 1, 500);
    load_lighting(slot);
    post_link_ready();
    load_haptics(slot);
    refresh_haptics(0xff);
    queue_event(1, 0x10, source, slot, NULL, 0);
    trace_log("mbx F EvtSL p%u s%u", source, slot);
}

static void select_default_slot(void)
{
    uint8_t slot = 0;
    save_record(KEY_SLOT, &slot, sizeof(slot));
    config.slot = 0;
}

static void reset_mode(void)
{
    config.mode = CONNECTION_DONGLE;
    save_record(KEY_MODE, &config.mode, sizeof(config.mode));
}

static void reset_settings(uint8_t mask)
{
    trace_log("mbx F RstCfg sc=%02X", mask);
    ResetScope scope = reset_scope(mask);
    if (scope.mode)
        reset_mode();
    if (scope.selection)
        select_default_slot();
    reset_records(mask);
    if (scope.pairing) {
        reset_mode_pairing(CONNECTION_BLUETOOTH);
        reset_mode_pairing(CONNECTION_SWITCH);
        reset_mode_pairing(CONNECTION_FLASHPLAY);
    }
    request_reboot();
    queue_event(1, 0x30, mask, 0, NULL, 0);
}

static void change_mode(ChangeOp operation, uint8_t requested)
{
    ModeChange change = resolve_mode(device_status()->mode, requested);
    uint8_t mode = change.mode;
    if (change.status == MODE_INVALID) {
        if (operation == SET_MODE)
            trace_log("mbx F Mode rej p%u", requested);
    } else {
        if (change.status == MODE_SAME) {
            if (operation == SWITCH_MODE)
                return;
            trace_log("mbx F Mode noop p%u", mode);
            return;
        }

        /* Only an explicit mode request updates flash and restarts pairing. */
        if (operation == SET_MODE)
            trace_log("mbx F Mode p%u", mode);
        config.mode = mode;
        status_mode(mode);
        if (operation == SET_MODE) {
            save_record(KEY_MODE, &config.mode, sizeof(config.mode));
            restart_pairing();
        }
    }
}

/* kept from the factory image, unused: nothing queues SET_TRIGGER_PROFILE */
static void trigger_profile(uint8_t requested)
{
    uint8_t mode = normalize_mode(requested);
    if ((mode == CONNECTION_DONGLE || mode == CONNECTION_BLUETOOTH) &&
        device_status()->mode != mode) {
        trace_log("mbx F TpProf p%u", mode);
        config.mode = mode;
        status_mode(mode);
        save_record(KEY_MODE, &config.mode, sizeof(config.mode));
        request_pairing_reboot(320);
    }
}

static void apply_changes(void)
{
    Change change;
    while (change_queue_take(&change)) {
        switch (change.operation) {
            case SELECT_SLOT:
                select_slot(change.source, change.value);
                break;
            case RESET_SETTINGS:
                reset_settings(change.value);
                break;
            case EDIT_MAPPING:
                edit_mapping(&change.edit);
                break;
            case PAIR_RADIO:
                apply_pairing(change.source, change.value);
                break;
            case SET_MODE:
            case SWITCH_MODE:
                change_mode(change.operation, change.value);
                break;
            case SET_TRIGGER_PROFILE:
                trigger_profile(change.value);
                break;
        }
    }
}

void request_save(uint8_t type, uint8_t key)
{
    save_type = type;
    save_key = key;
    save_pending = 1;
}

void request_record_reset(uint8_t mask)
{
    reset_mask = mask;
    reset_pending = 1;
}

uint8_t settings_busy(void)
{
    return save_pending || reset_pending;
}

static void process_config_requests(void)
{
    if (save_pending) {
        /* A7 echoes the requested ID in the log but flushes all pending writes. */
        uint8_t type = save_type;
        uint8_t key = save_key;
        save_pending = 0;
        flush_changes();
        trace_log("CFG save t=%u id=%02X ok", type, key);
    }
    if (reset_pending) {
        uint8_t mask = reset_mask;
        reset_pending = 0;
        reset_records(mask);
        trace_log("CFG rst %02X ok", mask);
    }
}

void settings_update(Inputs *inputs)
{
    if (loading)
        loading = false;
    if (inputs && inputs->battery_valid) {
        status_percent(inputs->battery_level);
        status_battery_step(inputs->battery_step);
    }
    if (mapping_pending)
        load_initial_profile();

    apply_changes();
    write_queue_tick();
    cache_tick(1);
    process_config_requests();
}
