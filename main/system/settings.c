#include "system/settings.h"
#include "storage/keys.h"
#include "system/change_queue.h"
#include "system/companion_power.h"
#include "system/connection_mode.h"
#ifdef F5_DYNAMIC_LIGHTING
#include "system/dynamic_lighting.h"
#endif
#include "system/live_records.h"
#include "system/haptic_config.h"
#include "system/stick_config.h"
#include "system/rebound_config.h"
#include "system/local_edit.h"
#include "system/modes.h"
#include "system/pairing.h"
#include "system/reboot.h"
#include "system/status.h"
#include "system/write_queue.h"
#include "base/sampling.h"
#include "base/trace.h"
#include "haptics/notify.h"
#include "profile/cache.h"
#include "profile/records.h"
#include "storage/records.h"
#include <stdbool.h>
#include <string.h>

static uint32_t profile_generation_count;

static struct {
    Settings config;
    /* Set while load_settings() reads the records it starts from. */
    bool loading;
    /* The selected slot's mapping is still to be loaded, which
     * settings_update() tries on every pass until it works. */
    bool mapping_pending;
    /* That load has failed once and the failure is in the trace. */
    bool mapping_failed;
    /* What a command has asked for and settings_update() does on its next
     * pass. The type and the key of a save are only traced. */
    bool save_pending, reset_pending;
    uint8_t save_type, save_key;
    ResetMask reset_mask;
} state;

/* During startup the record loader runs synchronously. A record that cannot
 * be read leaves `data` as it was. */
static void read_setting(uint8_t key, void *data, uint16_t size)
{
    if (!state.loading)
        return;
    const StorageKey *entry = storage_key(key);
    if (!entry || entry->size != size)
        return;
    load_record(key, data, size);
}

static ConnectionMode boot_mode(void)
{
    uint8_t stored = CONNECTION_DONGLE;
    read_setting(KEY_MODE, &stored, sizeof(stored));
    ConnectionMode preferred = normalize_mode(stored);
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
    ++profile_generation_count;
    change_queue_init();
    write_queue_init();
    state.loading = true;
    state.mapping_pending = true;
    /* This runs before anything reads a sample or hears the display board,
     * so the modules that follow those start over here. */
    local_edit_init();
    settings_loading();
    companion_power_init();
    status_battery_step(5);

    state.config.mode = boot_mode();
    state.config.slot = boot_slot();

    read_setting(KEY_GLOBAL, &state.config.global, sizeof(state.config.global));
    uint8_t old = state.config.global.stick_bits;
    int bits = stick_resolution(old);
    state.config.global.stick_bits = bits;
    if (old != bits)
        save_record(KEY_GLOBAL, &state.config.global, sizeof(state.config.global));
    load_calibration();

    settings_clamp_slot();
    load_haptics(state.config.slot);
    hcfg_load(state.config.slot);
    dbcf_load();
    rbcf_load();
    init_pairing();
}

uint32_t profile_generation(void)
{
    return profile_generation_count;
}

const Settings *settings(void)
{
    return &state.config;
}

void settings_set_global(const GlobalConfig *config)
{
    state.config.global = *config;
}

void settings_clamp_slot(void)
{
    if (state.config.slot >= SLOT_COUNT)
        state.config.slot = 0;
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
    if (!hcfg_reset(slot))
        trace_log("HCFG reset failed s%u", slot);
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

static ResetScope reset_scope(ResetMask mask)
{
    ResetScope scope = {.valid = true};
    uint8_t slot = mask;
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
    } else if (slot < SLOT_COUNT) {
        scope.first = slot;
        scope.count = 1;
    } else {
        scope.valid = false;
    }
    return scope;
}

/* Deletes the records the mask names and loads the selected slot again. The
 * mode, the selected slot and the pairings are left to reset_settings(). */
void reset_records(ResetMask mask)
{
    ResetScope scope = reset_scope(mask);
    if (!scope.valid)
        return;
    ++profile_generation_count;

    if (scope.global) {
        write_queue_cancel(KEY_GLOBAL);
        delete_blob(KEY_GLOBAL);
        reset_record(KEY_GLOBAL, &state.config.global, sizeof(state.config.global));
        if (!dbcf_reset())
            trace_log("DBCF reset failed");
        if (!rbcf_reset())
            trace_log("RBCF reset failed");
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
    uint8_t slot = state.config.slot;
    /* Do not reload untouched live profile records: their delayed writes
     * point at these buffers, and flash may still contain the prior edit. */
    if (!cache_active() || cache_slot() != slot ||
        (slot >= scope.first && slot - scope.first < scope.count)) {
        cache_invalidate();
        cache_select(slot);
        load_lighting(slot);
        load_haptics(slot);
        hcfg_load(slot);
    }
#ifdef F5_DYNAMIC_LIGHTING
    dynamic_lighting_enable(false);
    if (dynamic_lighting_dirty())
        (void)dynamic_lighting_save();
#endif
    request_haptics_reload(RELOAD_ALL);
}

static void flush_changes(void)
{
    write_queue_flush();
    if (cache_dirty())
        cache_schedule(cache_slot(), 0);
}

static void load_initial_profile(void)
{
    uint8_t slot = state.config.slot;
    int result = cache_load(slot);
    if (!result) {
        enqueue_mapping();
        load_lighting(slot);
        settings_lighting_changed();
        state.mapping_pending = false;
    } else if (!state.mapping_failed) {
        state.mapping_failed = true;
        trace_log("mbx F MapLdFail sl%u rc%d", slot, result);
    }
}

/* How long a newly selected slot waits for its write, in passes of the device
 * task. */
enum { SLOT_SAVE_DELAY = 500 };

/* Flush the outgoing slot before reusing the live buffers. */
static bool select_slot(uint8_t source, uint8_t slot)
{
    trace_log("mbx F Slot p%u s%u", source, slot);
    if (slot >= SLOT_COUNT) {
        trace_log("mbx F SlotErr range");
        return false;
    }
    flush_changes();
    /* Retain live profile buffers on a refused write. The host can read
     * the unchanged actual slot via A1, retry A7, or explicitly reset. */
    if (write_queue_profile_pending(state.config.slot)) {
        trace_log("mbx F SlotErr save");
        return false;
    }
    if (cache_load(slot)) {
        trace_log("mbx F SlotErr load");
        return false;
    }
    ++profile_generation_count;
    enqueue_mapping();
    state.config.slot = slot;
    settings_mapping_changed();
    write_queue_schedule(KEY_SLOT, &state.config.slot, sizeof(state.config.slot), SLOT_SAVE_DELAY);
    load_lighting(slot);
    settings_lighting_changed();
    load_haptics(slot);
    hcfg_load(slot);
    request_haptics_reload(RELOAD_ALL);
    settings_change_done(SELECT_SLOT, source, slot);
    trace_log("mbx F EvtSL p%u s%u", source, slot);
    return true;
}

static void select_default_slot(void)
{
    uint8_t slot = 0;
    save_record(KEY_SLOT, &slot, sizeof(slot));
    state.config.slot = 0;
}

static void reset_mode(void)
{
    state.config.mode = CONNECTION_DONGLE;
    save_record(KEY_MODE, &state.config.mode, sizeof(state.config.mode));
}

static void reset_settings(ResetMask mask)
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
    settings_change_done(RESET_SETTINGS, 0, mask);
}

static void change_mode(ChangeOp operation, uint8_t requested)
{
    ModeChange change = resolve_mode(device_status()->mode, requested);
    ConnectionMode mode = change.mode;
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
        state.config.mode = mode;
        status_mode(mode);
        if (operation == SET_MODE) {
            save_record(KEY_MODE, &state.config.mode, sizeof(state.config.mode));
            restart_pairing();
        }
    }
}

static void apply_changes(void)
{
    Change change;
    while (change_queue_take(&change)) {
        switch (change.operation) {
            case SELECT_SLOT:
                (void)select_slot(change.source, change.value);
                break;
            case SELECT_HOST_SLOT:
                /* Re-selecting the actual slot is a no-op, even with dirty edits. */
                settings_host_slot_done(change.value, change.value == state.config.slot ||
                                                          select_slot(change.source, change.value));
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
        }
    }
}

void request_save(uint8_t type, uint8_t key)
{
    state.save_type = type;
    state.save_key = key;
    state.save_pending = true;
}

void request_record_reset(ResetMask mask)
{
    state.reset_mask = mask;
    state.reset_pending = true;
}

bool settings_busy(void)
{
    return state.save_pending || state.reset_pending;
}

static void process_config_requests(void)
{
    if (state.save_pending) {
        /* A7 echoes the requested ID in the log but flushes all pending writes. */
        uint8_t type = state.save_type;
        uint8_t key = state.save_key;
        state.save_pending = false;
        flush_changes();
#ifdef F5_DYNAMIC_LIGHTING
        if (dynamic_lighting_dirty()) {
            bool saved = dynamic_lighting_save();
            trace_log("CFG dynLit %u", saved ? 1 : 0);
        }
#endif
        trace_log("CFG save t=%u id=%02X ok", type, key);
    }
    if (state.reset_pending) {
        ResetMask mask = state.reset_mask;
        state.reset_pending = false;
        reset_records(mask);
        trace_log("CFG rst %02X ok", mask);
    }
}

void settings_update(Inputs *inputs)
{
    state.loading = false;
    /* The differential and the emulator tests run device_update() without
     * inputs. The scheduler always has them. */
    if (inputs && inputs->battery.valid) {
        status_percent(inputs->battery.level);
        status_battery_step(inputs->battery.step);
    }
    if (state.mapping_pending)
        load_initial_profile();

    apply_changes();
    write_queue_tick();
    cache_tick(1);
    process_config_requests();
    dbcf_service();
    rbcf_service();
}
