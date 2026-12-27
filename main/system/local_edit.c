#include "system/local_edit.h"
#include "input/remap.h"
#include "system/live_records.h"
#include "system/settings.h"
#include "base/trace.h"
#include "haptics/notify.h"
#include "mapping/edit.h"
#include "mapping/xmul.h"
#include "profile/cache.h"
#include "profile/save_policy.h"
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

/* The part of the mapping record an edit works on: what follows the header,
 * how many bytes of it are used and how many it may grow to. */
typedef struct {
    uint8_t *data;
    unsigned size, limit;
} MappingPatch;

static bool patch_ok(XmulError rc)
{
    if (rc != XMUL_OK) {
        trace_log("mbx F MpPatErr rc%d", rc);
        return false;
    }
    return true;
}

static bool edit_button(MappingPatch *patch, uint8_t source, uint8_t target)
{
    trace_log("mbx F MpSimpleReq %u>%u", source, target);
    XmulError rc = xmul_set_button(patch->data, &patch->size, patch->limit, source, target, 0);
    if (rc != XMUL_OK)
        return patch_ok(rc);
    trace_log("mbx F MpSimple %u>%u", source, target);
    if (source >= STANDARD_KEYS && source < LOCAL_KEYS)
        saved_targets[source - STANDARD_KEYS] = target;
    return true;
}

/* Binds the source to the button as a turbo, or as a plain button again. */
static bool set_turbo(MappingPatch *patch, uint8_t source, uint8_t button, bool on)
{
    XmulError rc;
    if (on)
        rc = xmul_set_turbo(patch->data, &patch->size, patch->limit, source, button);
    else
        rc = xmul_set_button(patch->data, &patch->size, patch->limit, source, button, 0);
    if (rc == XMUL_OK)
        trace_log("mbx F MpTurbo %u>%u %s", source, button, on ? "on" : "off");
    return patch_ok(rc);
}

/* A standard button turns its own turbo on unless it has one already. */
static bool toggle_turbo_standard(MappingPatch *patch, uint8_t source, uint8_t button, bool *on)
{
    Binding binding = BINDING_NONE;
    if (button >= STANDARD_KEYS) {
        trace_log("mbx F MpPatErr turbo tgt%u", button);
        return false;
    }
    trace_log("mbx F MpTurboReq %u>%u", source, button);
    xmul_binding(patch->data, patch->size, source, &binding, NULL);
    *on = binding != BINDING_TURBO;
    return set_turbo(patch, source, button, *on);
}

/* An extra button toggles turbo on the standard button it is bound to. When
 * its binding does not name one, the last one it was bound to is used. */
static bool toggle_turbo_extra(MappingPatch *patch, uint8_t source, uint8_t button, bool *on)
{
    Binding binding = BINDING_NONE;
    unsigned index = source - STANDARD_KEYS;
    if (xmul_binding(patch->data, patch->size, source, &binding, &button) == XMUL_OK &&
        (binding == BINDING_BUTTON || binding == BINDING_TURBO) && button < STANDARD_KEYS) {
        saved_targets[index] = button;
    } else {
        button = saved_targets[index];
        if (button >= STANDARD_KEYS) {
            trace_log("mbx F MpTurboMiss s%u", source);
            return false;
        }
    }
    trace_log("mbx F MpTurboReq %u>%u", source, button);
    if (binding != BINDING_BUTTON && binding != BINDING_TURBO) {
        trace_log("mbx F MpTurboSkip s%u k%d", source, binding);
        return false;
    }
    *on = binding == BINDING_BUTTON;
    return set_turbo(patch, source, button, *on);
}

static bool edit_turbo(MappingPatch *patch, uint8_t source, uint8_t target, bool *on)
{
    if (source >= LOCAL_KEYS) {
        trace_log("mbx F MpPatErr turbo src%u", source);
        return false;
    }
    if (source >= STANDARD_KEYS)
        return toggle_turbo_extra(patch, source, target, on);
    return toggle_turbo_standard(patch, source, target, on);
}

static bool edit_stick(MappingPatch *patch, uint8_t source, uint8_t direction)
{
    if (source >= LOCAL_KEYS || direction >= STICK_DIRECTIONS) {
        trace_log("mbx F MpPatErr joy s%u t%u", source, direction);
        return false;
    }
    trace_log("mbx F MpJoyReq %u>d%u", source, direction);
    XmulError rc = xmul_set_stick(patch->data, &patch->size, patch->limit, source, direction);
    if (rc == XMUL_OK) {
        if (source >= STANDARD_KEYS)
            saved_targets[source - STANDARD_KEYS] = 0xff;
        trace_log("mbx F MpJoy %u>d%u", source, direction);
    }
    return patch_ok(rc);
}

static bool edit_grip(MappingPatch *patch, uint8_t level)
{
    trace_log("mbx F MpGripReq %u", level);
    return patch_ok(xmul_set_grip(patch->data, &patch->size, patch->limit, level));
}

/* Carries the edit out on the payload. turbo_on is set by a turbo edit alone. */
static bool apply_edit(MappingPatch *patch, const LocalEdit *edit, bool *turbo_on)
{
    switch (edit->operation) {
        case LOCAL_EDIT_BUTTON:
            return edit_button(patch, edit->source, edit->target);
        case LOCAL_EDIT_TURBO:
            return edit_turbo(patch, edit->source, edit->target, turbo_on);
        case LOCAL_EDIT_STICK:
            return edit_stick(patch, edit->source, edit->target);
        case LOCAL_EDIT_GRIP:
            return edit_grip(patch, edit->source);
        default:
            trace_log("mbx F MpPatErr op");
            return false;
    }
}

/* One pulse says turbo is on, two that it is off. */
static const Pulse turbo_on_pulse = {
    .type = PULSE_CUSTOM, .left = 128, .right = 128, .on_ms = 200, .off_ms = 0, .repeat = 1};
static const Pulse turbo_off_pulse = {
    .type = PULSE_CUSTOM, .left = 128, .right = 128, .on_ms = 200, .off_ms = 250, .repeat = 2};

void edit_mapping(const LocalEdit *edit)
{
    uint8_t slot = edit->slot;
    /* A quick switch can precede this edit in the same change queue.
     * Never replace the selected mapping with the old gesture's slot. */
    if (settings()->slot != slot || (cache_active() && cache_slot() != slot)) {
        trace_log("mbx F MpPatErr stale");
        return;
    }
    if (!cache_active() && cache_load(slot)) {
        trace_log("mbx F MpPatErr load");
        return;
    }

    uint8_t *record = cache_edit();
    unsigned limit = cache_capacity();
    uint16_t total = cache_size();
    if (total < MAPPING_HEADER || limit < MAPPING_HEADER) {
        trace_log("mbx F MpPatErr hdr sz%u", total);
        return;
    }

    MappingPatch patch = {record + MAPPING_HEADER, total - MAPPING_HEADER, limit - MAPPING_HEADER};
    bool turbo_on = false;
    if (!apply_edit(&patch, edit, &turbo_on))
        return;

    seal_mapping(record, patch.size);
    if (cache_resize(slot, patch.size + MAPPING_HEADER)) {
        trace_log("mbx F MpPatErr commit");
        return;
    }
    cache_schedule(slot, SAVE_DELAY);
    settings_mapping_changed();
    enqueue_mapping();
    if (edit->operation == LOCAL_EDIT_TURBO)
        request_pulse(turbo_on ? turbo_on_pulse : turbo_off_pulse);
}
