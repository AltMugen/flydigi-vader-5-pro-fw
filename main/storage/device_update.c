#include "changes.h"
#include "cache.h"
#include "current.h"
#include "records.h"
#include "state.h"
#include "haptics/pulse.h"
#include "lighting/indication.h"
#include "mapping/patch.h"
#include "protocol/events.h"
#include "protocol/log.h"
#include "protocol/modes.h"
#include "protocol/profiles.h"
#include "protocol/signals.h"
#include "system/events.h"
#include "system/pairing.h"
#include "system/power.h"
#include <easyflash.h>
#include <stdbool.h>

enum { EDIT_BUTTON = 1, EDIT_TURBO, EDIT_GRIP, EDIT_STICK };
enum { STANDARD_KEYS = 14, LOCAL_KEYS = 22 };

static void write_model(void)
{
    uint8_t model = 0;
    if (model_request.state == ID_QUEUED)
        model_request.state = ID_WRITING;
    if (model_request.state != ID_WRITING)
        return;

    if (ef_set_env_blob(device_id_key, &model_request.requested, 1) != EF_NO_ERR) {
        model_request.state = ID_FAILED;
        model_request.model = device.model;
        return;
    }
    if (ef_get_env_blob(device_id_key, &model, 1, NULL) != 1 || model != model_request.requested) {
        model_request.state = ID_FAILED;
        model_request.model = device.model;
        return;
    }
    device.model = model;
    model_request.model = model;
    model_request.state = ID_SAVED;
}

static void enqueue_mapping(void)
{
    uint8_t slot = cache_slot();
    const uint8_t *data = cache_data();
    mapping_enqueue(slot, data, cache_size());
}

static void load_initial_profile(void)
{
    uint8_t slot = config.slot;
    int result = cache_load(slot);
    if (!result) {
        enqueue_mapping();
        load_lighting(slot);
        post_link_ready();
        mapping_pending = 0;
    } else if (!mapping_failed) {
        mapping_failed = 1;
        trace_log("mbx F MapLdFail sl%u rc%d", slot, result);
    }
}

static void select_slot(uint8_t source, uint8_t slot)
{
    trace_log("mbx F Slot p%u s%u", source, slot);
    if (slot >= 4) {
        trace_log("mbx F SlotErr range");
        return;
    }
    record_event(8, 0, 0);
    signal_reset(slot);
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

static void reset_slot(void)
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
    reset_slot();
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

static int edit_button(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t target)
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
    case EDIT_BUTTON:
        rc = edit_button(data, &size, limit, source, target);
        break;
    case EDIT_TURBO: {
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
                (binding == BINDING_BUTTON || binding == BINDING_TURBO) && button < STANDARD_KEYS) {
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
    case EDIT_STICK:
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
    case EDIT_GRIP:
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

static void change_mode(uint8_t operation, uint8_t requested)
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

static void save_pending(void)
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
        manager.loading = 0;
    if (inputs && inputs->battery_valid) {
        link.percent = inputs->battery_level;
        link.battery_step = inputs->battery_step;
    }
    if (mapping_pending)
        load_initial_profile();

    apply_changes();
    save_pending();
    cache_tick(1);
    if (power_state() != 1)
        pairing_tick();
    process_config_requests();
}
