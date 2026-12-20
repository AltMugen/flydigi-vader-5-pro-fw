#include "modes.h"
#include "log.h"
#include "signals.h"
#include "haptics/profile.h"
#include "storage/records.h"
#include "system/pairing.h"
#include "system/power.h"
#include "system/settings.h"
#include "system/status.h"
#include <stdbool.h>

/* Received mode IDs start at 1. Unassigned IDs have no transition. */
static const uint8_t mode_lookup[52] = {
    1, 2, 3, 4, 5, 6, [16] = 1, [18] = 5, [32] = 1, 3, [48] = 2, 4, 5, 6,
};

typedef struct {
    uint8_t bytes[2];
} OutputVersion;

typedef struct {
    uint8_t kind;
    OutputVersion version;
} VersionReport;

OutputVersion output_version;
static uint8_t last_flags;
static uint8_t dry;
static uint8_t last_mode, last_factory, mode_valid, factory_valid;
static uint8_t output_divider;

void update_link_flags(uint8_t flags)
{
    LinkState link = *link_state();
    link.flags = flags != 0;
    update_record(UPDATE_LINK, &link, sizeof link, 0);
    status_flags(link.flags);
}

void set_dry_run(uint8_t enabled)
{
    dry = enabled != 0;
    mode_valid = 0;
    factory_valid = 0;
    trace_log("mbx L DryRun %u", dry);
}

uint8_t dry_run(void)
{
    return dry;
}

static bool valid_mode(uint8_t index)
{
    if (index >= sizeof mode_lookup)
        return false;
    return mode_lookup[index] != 0;
}

static void set_mode(const uint8_t *data, uint8_t size)
{
    if (!size) {
        trace_log("mbx L Mode bad plen%u", size);
        return;
    }
    uint8_t raw = data[0];
    if (!raw) {
        if (dry) {
            if (mode_valid && last_mode == raw)
                return;
            mode_valid = 1;
            last_mode = raw;
            trace_log("mbx L Mode raw00 pair dry1");
        } else {
            trace_log("mbx L Mode raw00 pair dry0");
            if (on_dongle(link_state()->mode) || !link_state()->transport) {
                signal_pairing();
            } else {
                reset_current_pairing();
                restart_pairing();
            }
        }
        return;
    }
    uint8_t index = raw - 1;
    if (!valid_mode(index)) {
        trace_log("mbx L Mode raw%02X bad", raw);
        return;
    }
    uint8_t mode = mode_lookup[index];
    if (dry) {
        if (mode_valid && last_mode == raw)
            return;
        mode_valid = 1;
        last_mode = raw;
        trace_log("mbx L Mode raw%02X p%u", raw, mode);
    } else {
        trace_log("mbx L Mode raw%02X p%u", raw, mode);
        request_mode(mode);
    }
}

static void factory(const uint8_t *data, uint8_t size)
{
    if (!size)
        return;
    uint8_t kind = data[0];
    if (dry) {
        if (factory_valid && last_factory == kind)
            return;
        last_factory = kind;
        factory_valid = 1;
    }
    trace_log("mbx L Factory kind%u dry%u", kind, dry);
    if (dry)
        return;
    if (kind == 2)
        request_reset(0xff);
    else if (kind == 1)
        request_reset(0xfe);
}

void output_command(uint8_t command, const uint8_t *data, uint8_t size)
{
    switch (command) {
        case 0: {
            const VersionReport *report = (const VersionReport *)data;
            if (report->kind == 1)
                output_version = report->version;
            return;
        }
        case 4: {
            if (++output_divider < 50)
                return;
            uint8_t old = last_flags;
            last_flags = data[0];
            output_divider = 0;
            if (old != last_flags)
                update_link_flags(last_flags);
            return;
        }
        case 0x31:
            set_mode(data, size);
            return;
        case 0x32: {
            if (!size)
                return;
            uint8_t slot = data[0], current = settings()->slot;
            trace_log("mbx L Cfg s%u a%u", slot, current);
            if (slot < 4 && slot != current)
                request_slot(0, slot);
            return;
        }
        case 0x33: {
            if (!size)
                return;
            trace_log("mbx L Sleep %u", data[0]);
            Settings copy = *settings();
            copy.global.sleep_minutes = data[0];
            update_record(KEY_GLOBAL, &copy.global, sizeof copy.global, 10000);
            return;
        }
        case 0x34: {
            if (!size) {
                trace_log("0x34 ERR plen=0");
                return;
            }
            uint8_t level = data[0] > 100 ? 100 : data[0];
            /* Level edits only carry a slot and source. */
            LocalEdit edit;
            edit.operation = LOCAL_EDIT_GRIP;
            edit.slot = settings()->slot;
            edit.source = level;
            trace_log("0x34 Vib L%u→%u s%u", level, level, edit.slot);
            request_edit(&edit);
            return;
        }
        case 0x35: {
            if (size < 2) {
                trace_log("0x35 ERR plen%u", size);
                return;
            }
            uint8_t left = data[0], right = data[1];
            if (left > 5 || right > 5) {
                trace_log("0x35 ERR type l%u r%u", left, right);
                return;
            }
            trace_log("0x35 TrigType l%u r%u dry%u", left, right, dry);
            if (!dry) {
                set_trigger_type(0, left);
                set_trigger_type(1, right);
            }
            return;
        }
        case 0x3f:
            factory(data, size);
            return;
        default:
            break;
    }
}

uint8_t normalize_mode(uint8_t mode)
{
    if (mode < CONNECTION_DONGLE || mode > CONNECTION_LAST)
        return CONNECTION_DONGLE;
    if (mode == CONNECTION_DONGLE_ALIAS)
        return CONNECTION_DONGLE;
    if (mode == CONNECTION_BLUETOOTH_ALIAS)
        return CONNECTION_BLUETOOTH;
    return mode;
}

ModeChange resolve_mode(uint8_t current, uint8_t requested)
{
    if (requested < CONNECTION_DONGLE || requested > CONNECTION_LAST)
        return (ModeChange){0, MODE_INVALID};
    uint8_t mode = normalize_mode(requested);
    return (ModeChange){mode, mode == current ? MODE_SAME : MODE_CHANGED};
}
