#include "cache.h"
#include "changes.h"
#include "current.h"
#include "records.h"
#include "haptics/profile.h"
#include "haptics/pulse.h"
#include "input/calibration.h"
#include "lighting/indication.h"
#include "mapping/mapping.h"
#include "mapping/patch.h"
#include "protocol/diagnostics.h"
#include "protocol/events.h"
#include "protocol/log.h"
#include "protocol/modes.h"
#include "protocol/profiles.h"
#include "protocol/signals.h"
#include "protocol/transfer.h"
#include "system/board.h"
#include "system/device.h"
#include "system/events.h"
#include "system/pairing.h"
#include "system/power.h"
#include "system/scheduler.h"
#include "system/settings.h"
#include "system/status.h"
#include <easyflash.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

const char global_key[] = "sys.gcfg";
const char mode_key[] = "sys.mode";

enum {
    RESET_GLOBAL = 0x80,
    RESET_WITH_PAIRING = 0xfd,
    RESET_PROFILES = 0xfe,
    RESET_WITH_CALIBRATION = 0xff
};

typedef struct {
    RecordId key;
    const void *data;
    uint16_t size, delay;
    uint8_t active;
} PendingWrite;

enum { CHANGE_CAPACITY = 16, WRITE_CAPACITY = 8 };

/* Commands enqueue changes. The device task applies them in FIFO order and
 * coalesces delayed flash writes by key. */
typedef struct {
    Change queue[CHANGE_CAPACITY];
    uint8_t read, write, count;
    PendingWrite pending[WRITE_CAPACITY];
    bool loading;
} SettingsManager;

_Static_assert(sizeof(SettingsManager) == 584, "configuration queues");

static SettingsManager manager;
static uint8_t saved_targets[8];

static LinkState link;
static Settings config;
static DeviceInfo device;
static HapticProfile haptics;
static StickRecord sticks;
static GyroRecord gyro, live_gyro;
static ModelChange model_request;

static bool mapping_pending, mapping_failed;

static void load_calibration(void)
{
    if (ef_get_env_blob(STICK_KEY, &sticks, sizeof(sticks), NULL) != sizeof(sticks) &&
        ef_get_env_blob(FACTORY_STICK_KEY, &sticks, sizeof(sticks), NULL) != sizeof(sticks))
        memset(&sticks, 0, sizeof(sticks));

    if (ef_get_env_blob(IMU_KEY, &gyro, sizeof(gyro), NULL) != sizeof(gyro))
        memset(&gyro, 0, sizeof(gyro));
    live_gyro = gyro;
}

static PendingWrite *find_write(RecordId key)
{
    PendingWrite *empty = NULL;
    for (int i = 0; i < WRITE_CAPACITY; ++i) {
        if (manager.pending[i].active) {
            if (manager.pending[i].key == key)
                return &manager.pending[i];
        } else if (!empty) {
            empty = &manager.pending[i];
        }
    }
    return empty;
}

static void schedule_write(uint8_t key, const void *data, uint16_t size, uint16_t delay)
{
    PendingWrite *entry = find_write(key);
    if (!entry)
        return;
    entry->key = key;
    entry->active = 1;
    entry->delay = delay;

    /* Repeated changes refresh the timer. Save the live profile at expiry. */
    if (key >= KEY_LIGHTING && key < KEY_SLOT) {
        entry->data = lighting_data();
        entry->size = lighting_size();
        return;
    }
    switch (key) {
        case KEY_STICKS:
        case KEY_FACTORY_STICKS:
            entry->data = &sticks;
            entry->size = sizeof(sticks);
            break;
        case KEY_MODE:
            entry->data = &config.mode;
            entry->size = sizeof(config.mode);
            break;
        case KEY_GLOBAL:
            entry->data = &config.global;
            entry->size = sizeof(config.global);
            break;
        case KEY_SLOT:
            entry->data = &config.slot;
            entry->size = sizeof(config.slot);
            break;
        case KEY_AUDIO ... KEY_MODE - 1:
            entry->data = &haptics;
            entry->size = sizeof(haptics);
            break;
        default:
            entry->data = data;
            entry->size = size;
    }
}

/* GPA6 RAM IDs select complete snapshots. Flash keys identify individual
 * records and include a slot number for mapping, lighting and motors. */
static uint16_t read_current(CurrentRecord kind, uint8_t *out, uint16_t capacity)
{
    uint16_t size;
    if (!out || !capacity)
        return 0;

    switch (kind) {
        case CURRENT_LINK:
            if (capacity < sizeof(link))
                break;
            memcpy(out, &link, sizeof(link));
            return sizeof(link);
        case CURRENT_SETTINGS:
            if (capacity < sizeof(config))
                break;
            memcpy(out, &config, sizeof(config));
            return sizeof(config);
        case CURRENT_DEVICE:
            if (capacity < sizeof(device))
                break;
            memcpy(out, &device, sizeof(device));
            return sizeof(device);
        case CURRENT_STICKS:
            if (capacity < sizeof(sticks))
                break;
            memcpy(out, &sticks, sizeof(sticks));
            return sizeof(sticks);
        case CURRENT_LIGHTING:
            size = lighting_size();
            if (!size || capacity < size)
                break;
            memcpy(out, lighting_data(), size);
            return size;
        case CURRENT_MAPPING:
            size = cache_size();
            if (!size || capacity < size)
                break;
            memcpy(out, cache_data(), size);
            return size;
        case CURRENT_HAPTICS:
            if (capacity < 2 * sizeof(haptics))
                break;
            memcpy(out, &haptics, sizeof(haptics));
            memcpy(out + sizeof(haptics), haptic_overrides(), sizeof(haptics));
            return 2 * sizeof(haptics);
        case CURRENT_GYRO:
            if (capacity < sizeof(live_gyro))
                break;
            memcpy(out, &live_gyro, sizeof(live_gyro));
            return sizeof(live_gyro);
    }
    return 0;
}

static uint16_t read_default(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint16_t size = 0;
    const void *record;
    if (!out || !capacity)
        return 0;
    switch (key) {
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            record = default_mapping(&size);
            break;
        case KEY_LIGHTING ... KEY_SLOT - 1:
            record = default_lighting(device.model, &size);
            break;
        case KEY_AUDIO ... KEY_MODE - 1:
            record = default_audio(&size);
            break;
        case KEY_GLOBAL:
            record = default_global(&size);
            break;
        default:
            return 0;
    }
    if (!record || !size || size > capacity)
        return 0;
    memcpy(out, record, size);
    return size;
}

static uint8_t dispatch_blob(uint16_t size, uint8_t key, uint8_t *out, uint8_t capacity,
                             uint8_t *written, uint8_t source)
{
    uint8_t id = 0;
    uint16_t chunks = 0;
    if (capacity < 5 || !size || start_blob(size, &id, &chunks))
        return 0xff;
    out[0] = id;
    out[1] = chunks;
    out[2] = chunks >> 8;
    out[3] = size;
    out[4] = size >> 8;
    *written = 5;
    trace_log("mbx U BlbDS %c r%u id%u", source, key, id);
    return 0;
}

int enqueue_change(const Change *change)
{
    if (manager.count >= CHANGE_CAPACITY)
        return -1;
    manager.queue[manager.write] = *change;
    manager.write = (manager.write + 1) % CHANGE_CAPACITY;
    manager.count++;
    return 0;
}

/* During startup the record loader runs synchronously. */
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
    memset(&manager, 0, sizeof(manager));
    manager.loading = true;
    mapping_pending = true;
    memset(saved_targets, 0xff, sizeof(saved_targets));
    link.battery_step = 5;

    config.mode = boot_mode();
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

void request_slot(uint8_t source, uint8_t slot)
{
    Change change;
    memset(&change, 0, sizeof(change));
    change.operation = SELECT_SLOT;
    change.source = source;
    change.value = slot;
    enqueue_change(&change);
}

void request_reset(uint8_t mask)
{
    Change change;
    memset(&change, 0, sizeof(change));
    change.operation = RESET_CONFIG;
    change.value = mask;
    enqueue_change(&change);
}

uint8_t mapping_active(void)
{
    return cache_active() != 0;
}

uint8_t mapping_slot(void)
{
    return cache_slot();
}

uint8_t *mapping_data(void)
{
    return cache_data();
}

uint16_t mapping_size(void)
{
    return cache_size();
}

uint8_t mapping_header(uint8_t slot, uint8_t *out)
{
    if (cache_active() && cache_slot() == slot && cache_size() >= MAPPING_HEADER) {
        const uint8_t *data = cache_data();
        out[0] = data[0];
        out[1] = data[1];
        out[2] = data[2];
        out[3] = data[3];
        return MAPPING_HEADER;
    }
    return read_blob(KEY_MAPPING + slot, out, MAPPING_HEADER) >= MAPPING_HEADER ? MAPPING_HEADER
                                                                                : 0;
}

void set_link_mode(uint8_t mode)
{
    link.mode = mode;
    status_mode(mode);
}

void set_transport(uint8_t transport)
{
    link.transport = transport & 15;
    status_transport(link.transport);
}

void set_link(uint8_t state)
{
    link.link = state;
    status_link(state);
}

LinkState *link_state(void)
{
    return &link;
}

Settings *settings(void)
{
    return &config;
}

DeviceInfo *device_info(void)
{
    return &device;
}

void set_resume_flag(uint8_t startup)
{
    LinkState next = link;
    next.startup = startup;
    link = next;
}

void request_model(uint8_t model)
{
    if (model_request.state != ID_QUEUED && model_request.state != ID_WRITING) {
        model_request.state = ID_QUEUED;
        model_request.requested = model;
        model_request.model = device.model;
    }
}

const ModelChange *model_change(void)
{
    return &model_request;
}

uint8_t model_pending(void)
{
    return model_request.state == ID_QUEUED || model_request.state == ID_WRITING;
}

void device_init(void)
{
    enum { VADER_5_PRO = 0x82 };
    memset(&device, 0, sizeof(device));
    int hardware = board_pin_status();

    {
        uint8_t model = 0;
        device.model = VADER_5_PRO;
        if (ef_get_env_blob(DEVICE_ID_KEY, &model, 1, NULL) != 1 || !model || model == 0xff)
            model = VADER_5_PRO;
        device.model = model;
    }

    uint32_t uid[3];
    read_uid(uid);
    memcpy(device.uid, uid, sizeof(uid));
    if (reset_reason() == RESET_WAKE)
        record_event(6, 0, 0);

    device.main_version[0] = 0x28;
    device.main_version[1] = 0x72;
    device.hardware = hardware;
    device.revision[0] = 5;
    device.revision[1] = 4;
    device.revision[2] = 1;
    device.features = FEATURE_IMU | FEATURE_LED | FEATURE_SWITCH | FEATURE_TRIGGER_VIBRATION;
    strncpy(device.name, product_name, sizeof(device.name));
    config.slot = config.slot < 4 ? config.slot : 0;

    memcpy(device.serial.id, uid, sizeof(uid));
    device.serial.prefix = 0x14;
    device.serial.id[0] = 0x20;
}

const HapticProfile *haptic_profile(void)
{
    return &haptics;
}

const StickRecord *stick_record(void)
{
    return &sticks;
}

const GyroRecord *gyro_record(void)
{
    return &gyro;
}

void publish_gyro(const GyroRecord *record)
{
    if (record)
        memcpy(&live_gyro, record, sizeof(live_gyro));
}

enum { NO_SAVE = UINT16_MAX };

static void cancel_write(RecordId key)
{
    for (uint8_t i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = manager.pending + i;
        if (p->active && p->key == key)
            p->active = 0;
    }
}

static void enqueue_mapping(void)
{
    uint8_t slot = cache_slot();
    const uint8_t *data = cache_data();
    mapping_enqueue(slot, data, cache_size());
}

static int enqueue_active_mapping(void)
{
    if (!cache_active())
        return -1;
    enqueue_mapping();
    return 0;
}

static bool fits_gyro(uint16_t size)
{
    if (size <= sizeof(gyro))
        return true;
    return false;
}

static bool has_bytes(uint16_t required, uint16_t size)
{
    if (required - size <= 0)
        return true;
    return false;
}

void update_record(uint8_t key, const void *data, uint16_t size, uint16_t delay)
{
    const uint8_t *bytes = data;
    switch (key) {
        case KEY_STICKS:
            if (data && size <= sizeof(sticks))
                memcpy(&sticks, data, size);
            if (delay != NO_SAVE) {
                RecordId id = startup_stage() == STAGE_FACTORY ? KEY_FACTORY_STICKS : KEY_STICKS;
                schedule_write(id, &sticks, sizeof(sticks), delay);
            }
            break;
        case KEY_IMU:
            if (data && fits_gyro(size))
                memcpy(&gyro, data, size);
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            if (data && size) {
                cache_replace(data, size);
                release_blob(data);
            }
            enqueue_active_mapping();
            cache_schedule(cache_slot(), delay);
            break;
        case KEY_LIGHTING ... KEY_SLOT - 1:
            set_lighting(data, size);
            post_link_ready();
            release_blob(data);
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        case KEY_SLOT:
            if (data && has_bytes(sizeof(config.slot), size)) {
                config.slot = *bytes;
                notify_mapping();
            }
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        case KEY_AUDIO ... KEY_MODE - 1:
            if (data && size <= sizeof(haptics))
                memcpy(&haptics, data, size);
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            else
                cancel_write(key);
            break;
        case KEY_MODE:
            if (data && has_bytes(sizeof(config.mode), size)) {
                config.mode = normalize_mode(*bytes);
                link.mode = config.mode;
            }
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        case KEY_GLOBAL: {
            unsigned bits = config.global.stick_bits;
            if (data && size <= sizeof(config.global)) {
                /* Only a full profile can signal a resolution change. */
                unsigned next = bits;
                if (size == sizeof(config.global))
                    next = ((const GlobalConfig *)data)->stick_bits;
                memcpy(&config.global, data, size);
                notify_mapping();
                if (next != bits)
                    signal_connected();
            }
            if (delay != NO_SAVE)
                schedule_write(key, data, size, delay);
            break;
        }
        case UPDATE_LINK:
            if (data && size <= sizeof(link))
                memcpy(&link, data, size);
            break;
        case UPDATE_DEVICE:
            if (data && size <= sizeof(device))
                memcpy(&device, data, size);
            break;
        default:
            break;
    }
}

void set_trigger_type(uint8_t side, uint8_t type)
{
    if (side > 1 || type > 5)
        return;
    if (haptics.presets[side].type == type)
        return;
    haptics.presets[side].type = type;
    update_record(KEY_AUDIO + config.slot, &haptics, sizeof(haptics), 0);
    refresh_haptics(1);
}

static void delete_profile(uint8_t mapping, uint8_t lighting, uint8_t audio)
{
    delete_blob(mapping);
    delete_blob(lighting);
    delete_blob(audio);
}

static void reset_slot_records(uint8_t slot)
{
    uint8_t mapping = KEY_MAPPING + slot;
    uint8_t lighting = KEY_LIGHTING + slot;
    uint8_t audio = KEY_AUDIO + slot;
    cache_cancel(slot);
    cancel_write(lighting);
    cancel_write(audio);
    delete_profile(mapping, lighting, audio);
}

static int check_slot(uint8_t mask)
{
    if (mask >= 4)
        return -1;
    return 0;
}

static bool matching_write(int active, RecordId pending, RecordId key)
{
    if (active > 0 && pending == key)
        return true;
    return false;
}

void reset_config(uint8_t mask)
{
    uint8_t global = 0, slots = 0, calibration = 0;
    int last = 3;
    if (mask >= RESET_WITH_PAIRING) {
        global = slots = 1;
        if (mask == RESET_WITH_CALIBRATION)
            calibration = 1;
        else if (mask == RESET_WITH_PAIRING)
            last = 7;
    } else if (mask == RESET_GLOBAL) {
        global = 1;
    } else if (check_slot(mask) == 0) {
        uint8_t lighting = KEY_LIGHTING + mask;
        cache_cancel(mask);
        for (uint8_t i = 0; i < WRITE_CAPACITY; ++i) {
            PendingWrite *p = &manager.pending[i];
            if (matching_write(p->active, p->key, lighting))
                p->active = 0;
        }
        cancel_write(KEY_AUDIO + mask);
        delete_profile(KEY_MAPPING + mask, lighting, KEY_AUDIO + mask);
    } else {
        return;
    }

    if (global) {
        cancel_write(KEY_GLOBAL);
        delete_blob(KEY_GLOBAL);
        reset_record(KEY_GLOBAL, &config.global, sizeof(config.global));
    }
    if (slots) {
        /* The pairing reset also clears the four additional profile slots. */
        for (int i = 0; i <= last; ++i)
            reset_slot_records(i);
    }
    if (calibration) {
        cancel_write(KEY_STICKS);
        cancel_write(KEY_IMU);
        delete_blob(KEY_STICKS);
        delete_blob(KEY_IMU);
        load_calibration();
    }

    uint8_t slot = config.slot < 4 ? config.slot : 0;
    config.slot = slot;
    cache_invalidate();
    cache_select(slot);
    load_lighting(slot);
    RecordId key = KEY_AUDIO + slot;
    if (load_record(key, &haptics, sizeof(haptics)) || haptics.version != 2)
        reset_record(key, &haptics, sizeof(haptics));
    refresh_haptics(0xff);
}

void flush_changes(void)
{
    for (unsigned i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = &manager.pending[i];
        if (p->active) {
            save_record(p->key, p->data, p->size);
            p->active = 0;
        }
    }
    if (cache_dirty())
        cache_schedule(cache_slot(), 0);
}

static void write_model(void)
{
    uint8_t model = 0;
    if (model_request.state == ID_QUEUED)
        model_request.state = ID_WRITING;
    if (model_request.state != ID_WRITING)
        return;

    if (ef_set_env_blob(DEVICE_ID_KEY, &model_request.requested, 1) != EF_NO_ERR) {
        model_request.state = ID_FAILED;
        model_request.model = device.model;
        return;
    }
    if (ef_get_env_blob(DEVICE_ID_KEY, &model, 1, NULL) != 1 || model != model_request.requested) {
        model_request.state = ID_FAILED;
        model_request.model = device.model;
        return;
    }
    device.model = model;
    model_request.model = model;
    model_request.state = ID_SAVED;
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
    if (slot >= 4) {
        trace_log("mbx F SlotErr range");
        return;
    }
    record_event(8, 0, 0);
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
    uint8_t key = KEY_AUDIO + slot;
    if (load_record(key, &haptics, sizeof(haptics)) || haptics.version != 2)
        reset_record(key, &haptics, sizeof(haptics));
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
    config.mode = 1;
    save_record(KEY_MODE, &config.mode, sizeof(config.mode));
}

static bool reset_selected_slot(bool selected, uint8_t mask)
{
    if (!selected)
        return false;
    select_default_slot();
    reset_config(mask);
    return true;
}

static void reset_settings(uint8_t mask)
{
    trace_log("mbx F RstCfg sc=%02X", mask);
    bool restore_mode = false, restore_slot = false;
    if (mask == RESET_WITH_CALIBRATION || mask == RESET_WITH_PAIRING) {
        restore_mode = true;
        restore_slot = true;
    } else if (mask == RESET_PROFILES) {
        restore_slot = true;
    }

    if (restore_mode)
        reset_mode();
    if (mask == RESET_WITH_PAIRING) {
        reset_selected_slot(true, mask);
        reset_mode_pairing(2);
        reset_mode_pairing(5);
        reset_mode_pairing(6);
    } else if (!reset_selected_slot(restore_slot, mask)) {
        reset_config(mask);
    }
    request_reboot();
    queue_event(1, 0x30, mask, 0, NULL, 0);
}

static bool patch_ok(int rc)
{
    if (rc) {
        trace_log("mbx F MpPatErr rc%d", rc);
        return false;
    }
    return true;
}

static int edit_button(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                       uint8_t target)
{
    trace_log("mbx F MpSimpleReq %u>%u", source, target);
    int rc = mapping_set_button(data, size, limit, source, target, 0);
    if (rc)
        return rc;
    trace_log("mbx F MpSimple %u>%u", source, target);
    if (source >= STANDARD_KEYS && source < LOCAL_KEYS)
        saved_targets[source - STANDARD_KEYS] = target;
    return 0;
}

static int check_turbo_binding(Binding binding, uint8_t source)
{
    if (binding == BINDING_TURBO)
        return 0;
    trace_log("mbx F MpTurboSkip s%u k%d", source, binding);
    return -1;
}

static void edit_mapping(const LocalEdit *edit)
{
    uint8_t slot = edit->slot;
    if ((cache_slot() != slot || !cache_active()) && cache_load(slot)) {
        trace_log("mbx F MpPatErr load");
        return;
    }

    uint8_t *record = cache_data();
    unsigned limit = cache_capacity();
    uint16_t total = cache_size();
    bool header_fits = true;
    if (total < MAPPING_HEADER)
        header_fits = false;
    if (limit < MAPPING_HEADER)
        header_fits = false;
    if (!header_fits) {
        trace_log("mbx F MpPatErr hdr sz%u", total);
        return;
    }

    uint8_t *data = record + MAPPING_HEADER;
    unsigned size = total - MAPPING_HEADER;
    limit -= MAPPING_HEADER;
    uint8_t source = edit->source;
    uint8_t target = edit->target;
    bool pulse = false, turbo = false;
    int rc;

    switch (edit->operation) {
        case LOCAL_EDIT_BUTTON:
            rc = edit_button(data, &size, limit, source, target);
            break;
        case LOCAL_EDIT_TURBO: {
            Binding binding = BINDING_NONE;
            uint8_t button = target;
            if (source >= LOCAL_KEYS) {
                trace_log("mbx F MpPatErr turbo src%u", source);
                return;
            }
            bool extra = source >= STANDARD_KEYS;
            if (extra) {
                /* An extra button needs its last usable target when toggling turbo. */
                unsigned index = source - STANDARD_KEYS;
                if (!mapping_binding(data, size, source, &binding, &button) &&
                    (binding == BINDING_BUTTON || binding == BINDING_TURBO) &&
                    button < STANDARD_KEYS) {
                    saved_targets[index] = button;
                } else {
                    button = saved_targets[index];
                    if (button >= STANDARD_KEYS) {
                        trace_log("mbx F MpTurboMiss s%u", source);
                        return;
                    }
                }
            } else if (button >= STANDARD_KEYS) {
                trace_log("mbx F MpPatErr turbo tgt%u", button);
                return;
            }
            if (extra) {
                trace_log("mbx F MpTurboReq %u>%u", source, button);
                if (binding == BINDING_BUTTON)
                    turbo = true;
                else if (check_turbo_binding(binding, source) != 0)
                    return;
            } else {
                trace_log("mbx F MpTurboReq %u>%u", source, button);
                mapping_binding(data, size, source, &binding, NULL);
                if (binding != BINDING_TURBO)
                    turbo = true;
            }
            if (turbo)
                rc = mapping_set_turbo(data, &size, limit, source, button);
            else
                rc = mapping_set_button(data, &size, limit, source, button, 0);
            if (!rc) {
                trace_log("mbx F MpTurbo %u>%u %s", source, button, turbo ? "on" : "off");
                pulse = true;
            }
            break;
        }
        case LOCAL_EDIT_STICK:
            if (source >= LOCAL_KEYS || target >= 8) {
                trace_log("mbx F MpPatErr joy s%u t%u", source, target);
                return;
            }
            trace_log("mbx F MpJoyReq %u>d%u", source, target);
            rc = mapping_set_stick(data, &size, limit, source, target);
            if (!rc) {
                if (source >= STANDARD_KEYS)
                    saved_targets[source - STANDARD_KEYS] = 0xff;
                trace_log("mbx F MpJoy %u>d%u", source, target);
            }
            break;
        case LOCAL_EDIT_GRIP:
            trace_log("mbx F MpGripReq %u", source);
            rc = mapping_set_grip(data, &size, limit, source);
            break;
        default:
            trace_log("mbx F MpPatErr op");
            return;
    }

    if (!patch_ok(rc))
        return;
    seal_mapping(record, size);
    if (cache_resize(slot, size + MAPPING_HEADER)) {
        trace_log("mbx F MpPatErr commit");
        return;
    }
    cache_schedule(slot, 10000);
    notify_mapping();
    enqueue_mapping();
    if (pulse) {
        if (turbo) {
            Pulse feedback = {0, 128, 128, 200, 0, 1};
            play_pulse(feedback);
        } else {
            Pulse feedback = {0, 128, 128, 200, 250, 2};
            play_pulse(feedback);
        }
    }
}

static void change_mode(ChangeOp operation, uint8_t requested)
{
    ModeChange change = resolve_mode(link.mode, requested);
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
        link.mode = mode;
        status_mode(mode);
        if (operation == SET_MODE) {
            save_record(KEY_MODE, &config.mode, sizeof(config.mode));
            restart_pairing();
        }
    }
}

static void trigger_profile(uint8_t requested)
{
    uint8_t mode = normalize_mode(requested);
    if ((mode == 1 || mode == 2) && link.mode != mode) {
        trace_log("mbx F TpProf p%u", mode);
        config.mode = mode;
        link.mode = mode;
        status_mode(mode);
        save_record(KEY_MODE, &config.mode, sizeof(config.mode));
        restart_pairing_after(320);
    }
}

static void apply_changes(void)
{
    Change change;
    for (;;) {
        if (!manager.count)
            return;
        change = manager.queue[manager.read];
        manager.read = (manager.read + 1) % CHANGE_CAPACITY;
        manager.count--;
        switch (change.operation) {
            case READ_RECORD:
                trace_log("mbx F RdR r%u", change.key);
                load_record(change.key, change.data, change.size);
                break;
            case SELECT_SLOT:
                select_slot(change.source, change.value);
                break;
            case RESET_CONFIG:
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

static void tick_pending_writes(void)
{
    for (unsigned i = 0; i < WRITE_CAPACITY; ++i) {
        PendingWrite *p = &manager.pending[i];
        if (!p->active)
            continue;
        if (p->delay)
            --p->delay;
        if (!p->delay) {
            save_record(p->key, p->data, p->size);
            p->active = 0;
        }
    }
}

void device_update(Inputs *inputs)
{
    write_model();
    if (manager.loading)
        manager.loading = false;
    if (inputs && inputs->battery_valid) {
        link.percent = inputs->battery_level;
        link.battery_step = inputs->battery_step;
    }
    if (mapping_pending)
        load_initial_profile();

    apply_changes();
    tick_pending_writes();
    cache_tick(1);
    if (power_state() != 1)
        pairing_tick();
    process_config_requests();
}

uint16_t get_snapshot(CurrentRecord kind, uint8_t *out, uint16_t capacity)
{
    return read_current(kind, out, capacity);
}

uint8_t set_snapshot(CurrentRecord kind, const uint8_t *data, uint16_t size, uint16_t delay)
{
    if (!data || !size)
        return 1;
    if (kind == CURRENT_MAPPING) {
        if (cache_replace(data, size))
            return 1;
        enqueue_active_mapping();
        cache_schedule(cache_slot(), delay);
        notify_mapping();
        return 0;
    }
    if (kind == CURRENT_LIGHTING) {
        uint8_t slot = config.slot;
        if (size > 256)
            return 1;
        set_lighting(data, size);
        post_link_ready();
        if (delay != NO_SAVE)
            schedule_write(KEY_LIGHTING + slot, data, size, delay);
        return 0;
    }
    return 1;
}

static uint16_t read_stored(uint8_t key, uint8_t *out, uint16_t capacity)
{
    if (!out || !capacity)
        return 0;

    size_t size;
    switch (key) {
        case KEY_STICKS:
            return ef_get_env_blob(STICK_KEY, out, capacity, NULL);
        case KEY_IMU:
            return ef_get_env_blob(IMU_KEY, out, capacity, NULL);
        case KEY_FACTORY_STICKS:
            return ef_get_env_blob(FACTORY_STICK_KEY, out, capacity, NULL);
        case KEY_MAPPING ... KEY_LIGHTING - 1:
        case KEY_LIGHTING ... KEY_SLOT - 1:
            size = read_blob(key, out, capacity);
            if (size)
                return size;
            return read_default(key, out, capacity);
        case KEY_SLOT:
            *out = config.slot;
            return 1;
        case KEY_AUDIO ... KEY_MODE - 1: {
            const StorageKey *entry = storage_key(key);
            if (!entry)
                return 0;
            size = ef_get_env_blob(entry->name, out, capacity, NULL);
            if (size)
                return size;
            return read_default(key, out, capacity);
        }
        case KEY_GLOBAL: {
            size = ef_get_env_blob(global_key, out, capacity, NULL);
            if (size >= sizeof(config.global))
                return sizeof(config.global);
            uint16_t len = 0;
            const void *preset = default_global(&len);
            if (!preset || !len || len > capacity)
                return 0;
            memcpy(out, preset, len);
            return len;
        }
        case KEY_MODE:
            size = ef_get_env_blob(mode_key, out, capacity, NULL);
            if (size)
                return size;
            *out = config.mode;
            return 1;
        default:
            return 0;
    }
}

/* Only the selected slot has a live copy. Stored reads accept any slot. */
static uint16_t read_live(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint8_t slot = config.slot;
    uint16_t size;
    if (!out || !capacity)
        return 0;

    switch (key) {
        case KEY_STICKS:
            if (capacity < sizeof(sticks))
                break;
            memcpy(out, &sticks, sizeof(sticks));
            return sizeof(sticks);
        case KEY_IMU:
            if (capacity < sizeof(live_gyro))
                break;
            memcpy(out, &live_gyro, sizeof(live_gyro));
            return sizeof(live_gyro);
        case KEY_LIGHTING ... KEY_SLOT - 1:
            if (key != (uint8_t)(KEY_LIGHTING + slot))
                break;
            size = lighting_size();
            if (!size || size > capacity)
                break;
            memcpy(out, lighting_data(), size);
            return size;
        case KEY_MAPPING ... KEY_LIGHTING - 1:
            if (key != (uint8_t)(KEY_MAPPING + slot))
                break;
            size = cache_size();
            if (!size || size > capacity)
                break;
            memcpy(out, cache_data(), size);
            return size;
        case KEY_AUDIO ... KEY_MODE - 1:
            if (key != (uint8_t)(KEY_AUDIO + slot) || capacity < sizeof(haptics))
                break;
            memcpy(out, &haptics, sizeof(haptics));
            return sizeof(haptics);
        case KEY_SLOT:
            *out = slot;
            return 1;
        case KEY_MODE:
            *out = config.mode;
            return 1;
        case KEY_GLOBAL:
            if (capacity < sizeof(config.global))
                break;
            memcpy(out, &config.global, sizeof(config.global));
            return sizeof(config.global);
        default:
            break;
    }
    return 0;
}

static bool has_record_key(const uint8_t *request)
{
    if (request[3] < 3)
        return false;
    return true;
}

/* F, R and B identify flash records, live records and whole snapshots
 * respectively in the transfer log. The reply describes the queued blob. */
uint8_t read_settings(uint8_t op, const uint8_t *request, uint8_t size, uint8_t *out,
                      uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 0x41: {
            uint16_t limit = 0;
            if (request[3] < 3)
                return 0xfd;
            uint8_t *data = blob_buffer(&limit);
            if (!data)
                return 0xff;
            uint8_t key = request[6];
            uint16_t bytes = read_stored(key, data, limit);
            return dispatch_blob(bytes, key, out, capacity, written, 'F');
        }
        case 0x42:
            if (!has_record_key(request))
                return 0xfd;
            return commit_blob(request[6]) ? 0xff : 0;
        case 0x43:
            if (!has_record_key(request))
                return 0xfd;
            return abort_blob(request[6]) ? 0xff : 0;
        case 0x44:
            if (request[3] < 5)
                return 0xfd;
            return retry_blob(request[6], request[7] | request[8] << 8) ? 0xff : 0;
        case 0x46: {
            uint16_t limit = 0;
            if (has_record_key(request)) {
                uint8_t *data = blob_buffer(&limit);
                if (!data)
                    return 0xff;
                uint8_t key = request[6];
                uint16_t bytes = read_live(key, data, limit);
                return dispatch_blob(bytes, key, out, capacity, written, 'R');
            }
            return 0xfd;
        }
        case 0x47: {
            uint16_t limit = 0;
            if (!has_record_key(request))
                return 0xfd;
            uint8_t *data = blob_buffer(&limit);
            if (!data)
                return 0xff;
            uint8_t key = request[6];
            uint16_t bytes = read_current(key, data, limit);
            return dispatch_blob(bytes, key, out, capacity, written, 'B');
        }
        default:
            return 0xfe;
    }
}
