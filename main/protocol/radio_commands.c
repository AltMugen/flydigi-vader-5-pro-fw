#include "protocol/radio_commands.h"
#include "haptics/profile.h"
#include "protocol/command.h"
#include "protocol/signals.h"
#include "protocol/trace.h"
#include "storage/records.h"
#include "system/pairing.h"
#include "system/reboot.h"
#include "system/settings.h"
#include "system/status.h"
#include <stdbool.h>

enum {
    FLAG_COMMANDS = 50,      /* every 50th RADIO_CMD_LINK_FLAGS is looked at */
    SLEEP_SAVE_DELAY = 10000 /* passes of the device task before a new sleep time is saved */
};

/* Received mode IDs start at 1. Unassigned IDs have no transition. */
static const uint8_t mode_lookup[52] = {
    1, 2, 3, 4, 5, 6, [16] = 1, [18] = 5, [32] = 1, 3, [48] = 2, 4, 5, 6,
};

/* The payload of RADIO_CMD_VERSION. */
typedef struct {
    uint8_t kind;
    uint8_t version[2];
} VersionReport;

static RadioCommands radio;

void set_dry_run(uint8_t enabled)
{
    radio.dry = enabled != 0;
    radio.mode_seen = false;
    radio.reset_seen = false;
    trace_log("mbx L DryRun %u", radio.dry);
}

bool dry_run(void)
{
    return radio.dry;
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
        if (radio.dry) {
            if (radio.mode_seen && radio.last_mode == raw)
                return;
            radio.mode_seen = true;
            radio.last_mode = raw;
            trace_log("mbx L Mode raw00 pair dry1");
        } else {
            trace_log("mbx L Mode raw00 pair dry0");
            if (on_dongle(device_status()->mode) || !device_status()->transport) {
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
    if (radio.dry) {
        if (radio.mode_seen && radio.last_mode == raw)
            return;
        radio.mode_seen = true;
        radio.last_mode = raw;
        trace_log("mbx L Mode raw%02X p%u", raw, mode);
    } else {
        trace_log("mbx L Mode raw%02X p%u", raw, mode);
        request_mode(mode);
    }
}

static void reset(const uint8_t *data, uint8_t size)
{
    if (!size)
        return;
    uint8_t kind = data[0];
    if (radio.dry) {
        if (radio.reset_seen && radio.last_reset == kind)
            return;
        radio.last_reset = kind;
        radio.reset_seen = true;
    }
    trace_log("mbx L Factory kind%u dry%u", kind, radio.dry);
    if (radio.dry)
        return;
    if (kind == 2)
        request_reset(RESET_WITH_CALIBRATION);
    else if (kind == 1)
        request_reset(RESET_PROFILES);
}

void output_command(uint8_t command, const uint8_t *data, uint8_t size)
{
    switch (command) {
        case RADIO_CMD_VERSION: {
            const VersionReport *report = (const VersionReport *)data;
            if (report->kind == 1) {
                radio.version[0] = report->version[0];
                radio.version[1] = report->version[1];
            }
            return;
        }
        case RADIO_CMD_LINK_FLAGS: {
            if (++radio.flag_commands < FLAG_COMMANDS)
                return;
            uint8_t old = radio.link_flags;
            radio.link_flags = data[0];
            radio.flag_commands = 0;
            if (old != radio.link_flags)
                status_flags(radio.link_flags != 0);
            return;
        }
        case RADIO_CMD_MODE:
            set_mode(data, size);
            return;
        case RADIO_CMD_SLOT: {
            if (!size)
                return;
            uint8_t slot = data[0], current = settings()->slot;
            trace_log("mbx L Cfg s%u a%u", slot, current);
            if (slot < 4 && slot != current)
                request_slot(0, slot);
            return;
        }
        case RADIO_CMD_SLEEP_MINUTES: {
            if (!size)
                return;
            trace_log("mbx L Sleep %u", data[0]);
            Settings copy = *settings();
            copy.global.sleep_minutes = data[0];
            update_record(KEY_GLOBAL, &copy.global, sizeof copy.global, SLEEP_SAVE_DELAY);
            return;
        }
        case RADIO_CMD_GRIP_LEVEL: {
            if (!size) {
                trace_log("0x34 ERR plen=0");
                return;
            }
            uint8_t level = data[0] > 100 ? 100 : data[0];
            /* Level edits only carry a slot and source. */
            LocalEdit edit = {
                .operation = LOCAL_EDIT_GRIP, .slot = settings()->slot, .source = level};
            trace_log("0x34 Vib L%u→%u s%u", level, level, edit.slot);
            request_edit(&edit);
            return;
        }
        case RADIO_CMD_TRIGGER_TYPE: {
            if (size < 2) {
                trace_log("0x35 ERR plen%u", size);
                return;
            }
            uint8_t left = data[0], right = data[1];
            if (left > 5 || right > 5) {
                trace_log("0x35 ERR type l%u r%u", left, right);
                return;
            }
            trace_log("0x35 TrigType l%u r%u dry%u", left, right, radio.dry);
            if (!radio.dry) {
                set_trigger_type(0, left);
                set_trigger_type(1, right);
            }
            return;
        }
        case RADIO_CMD_RESET:
            reset(data, size);
            return;
        default:
            break;
    }
}
