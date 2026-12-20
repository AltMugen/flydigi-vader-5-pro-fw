#include "changes.h"
#include "settings.h"
#include "base/trace.h"
#include "haptics/pulse.h"
#include "mapping/mapping.h"
#include "mapping/xmul.h"
#include "protocol/profiles.h"
#include "storage/cache.h"
#include <stdbool.h>
#include <string.h>

/* The edits a local gesture makes to the selected slot's mapping: bind an
 * extra button, toggle turbo, bind a stick direction, bind a grip. */

/* What each extra button was last bound to, so that turbo can be toggled on
 * a button whose binding is no longer a plain one. */
static uint8_t saved_targets[8];

void local_edit_init(void)
{
    memset(saved_targets, 0xff, sizeof(saved_targets));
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
    int rc = xmul_set_button(data, size, limit, source, target, 0);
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

void edit_mapping(const LocalEdit *edit)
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
                if (!xmul_binding(data, size, source, &binding, &button) &&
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
                xmul_binding(data, size, source, &binding, NULL);
                if (binding != BINDING_TURBO)
                    turbo = true;
            }
            if (turbo)
                rc = xmul_set_turbo(data, &size, limit, source, button);
            else
                rc = xmul_set_button(data, &size, limit, source, button, 0);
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
            rc = xmul_set_stick(data, &size, limit, source, target);
            if (!rc) {
                if (source >= STANDARD_KEYS)
                    saved_targets[source - STANDARD_KEYS] = 0xff;
                trace_log("mbx F MpJoy %u>d%u", source, target);
            }
            break;
        case LOCAL_EDIT_GRIP:
            trace_log("mbx F MpGripReq %u", source);
            rc = xmul_set_grip(data, &size, limit, source);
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
