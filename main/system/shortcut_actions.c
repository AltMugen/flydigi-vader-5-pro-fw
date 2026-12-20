#include "system/shortcut_actions.h"
#include "display/board_pairing.h"
#include "haptics/notify.h"
#include "input/calibration_session.h"
#include "input/remap.h"
#include "input/shortcuts.h"
#include "protocol/trace.h"
#include "protocol/profiles.h"
#include "protocol/signals.h"
#include "system/change_queue.h"
#include "system/local_edit.h"
#include "system/pairing.h"
#include "system/reboot.h"
#include "system/service_sequence.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

/* What the controller does about each chord that input/shortcuts.c
 * recognises. */

/* One pulse on both motors before a factory reset. */
static const Pulse reset_pulse = {
    .type = PULSE_CUSTOM, .left = 64, .right = 64, .on_ms = 200, .off_ms = 0, .repeat = 1};

/* Two stronger pulses when a remapping gesture is taken. */
static const Pulse remap_pulse = {
    .type = PULSE_CUSTOM, .left = 128, .right = 128, .on_ms = 200, .off_ms = 200, .repeat = 2};

enum {
    /* From the pulse that announces a factory reset to the reset: the pulse
     * and a little more. */
    RESET_DELAY_MS = 220,
};

static ShortcutActions actions;

/* The mode a Menu + D-pad chord selects: only with the switch at Bluetooth
 * and off the cable. Up is Flashplay, right is Bluetooth, left is nothing. */
static ConnectionMode shortcut_mode(uint8_t direction, SwitchPosition selector, Transport transport)
{
    if (selector != SWITCH_AT_BLUETOOTH || transport == TRANSPORT_CABLE)
        return CONNECTION_NONE;
    if (direction == 0)
        return CONNECTION_FLASHPLAY;
    return direction == 2 ? CONNECTION_BLUETOOTH : CONNECTION_NONE;
}

static bool can_send_menu_home(ConnectionMode mode, Transport transport, LinkStatus link)
{
    if (link != LINK_CONNECTED)
        return false;
    if (transport == TRANSPORT_CABLE)
        return mode >= CONNECTION_DONGLE && mode <= CONNECTION_BLUETOOTH_ALIAS;
    return mode == CONNECTION_DONGLE && transport == TRANSPORT_WIRELESS;
}

static void menu_home(void)
{
    const DeviceStatus *s = device_status();
    if (can_send_menu_home(s->mode, s->transport, s->link))
        signal_menu_home();
}

static void toggle_turbo(uint8_t button, bool extra)
{
    if (!settings()->global.local_mapping) {
        trace_log("mbx Co Turbo blocked (local_map off)");
        return;
    }
    uint8_t source = shortcut_button(button);
    bool valid = extra ? source >= STANDARD_KEYS && source < LOCAL_KEYS : source < LOCAL_KEYS;
    if (!valid)
        return;
    LocalEdit edit;
    memset(&edit, 0, sizeof edit);
    edit.operation = LOCAL_EDIT_TURBO;
    edit.slot = settings()->slot;
    edit.source = source;
    edit.target = extra ? 0 : source;
    trace_log("mbx Co Turbo s%u b%u", edit.slot, source);
    request_edit(&edit);
}

static void select_mode(uint8_t direction)
{
    ConnectionMode mode = shortcut_mode(direction, actions.mode_switch, device_status()->transport);
    if (mode != CONNECTION_NONE && mode != device_status()->mode)
        request_mode(mode);
}

/* The mode whose pairing the chord clears, or CONNECTION_NONE when the radio
 * chip keeps it. */
static inline ConnectionMode pairing_target(void)
{
    ConnectionMode mode = device_status()->mode;
    if (actions.mode_switch == SWITCH_AT_BLUETOOTH)
        return mode == CONNECTION_FLASHPLAY ? CONNECTION_FLASHPLAY : CONNECTION_BLUETOOTH;
    if (!on_dongle(mode) && device_status()->transport != TRANSPORT_CABLE)
        return mode;
    return CONNECTION_NONE;
}

static void clear_pairing(void)
{
    ConnectionMode target = pairing_target();
    if (target != CONNECTION_NONE) {
        reset_mode_pairing(target);
        if (target != device_status()->mode)
            request_mode(target);
        else
            request_pairing_display();
    } else if (on_dongle(device_status()->mode) || device_status()->transport == TRANSPORT_CABLE) {
        signal_pairing();
    } else {
        reset_current_pairing();
        restart_pairing();
    }
    queue_notice("PAIR_CLEARED");
}

/* The reset follows the pulse that announces it. */
static void request_factory_reset(void)
{
    trace_log("[COMBO] factory reset\r\n");
    if (actions.reset_pending)
        return;
    request_pulse(reset_pulse);
    actions.reset_delay_ms = RESET_DELAY_MS;
    actions.reset_pending = true;
}

static void select_slot(uint8_t slot)
{
    if (!settings()->global.quick_switch)
        return;
    request_pulse((Pulse){.type = PULSE_SHORT});
    request_slot(0, slot);
}

static void on_shortcut(const ShortcutEvent *event)
{
    static const char *const messages[] = {
        [TRIGGER_SIMPLE] = "mbx Co Simple %u",
        [TRIGGER_TAP] = "mbx Co Short %u",
        [TRIGGER_HOLD] = "mbx Co Trig %u",
    };
    trace_log(messages[event->trigger], event->index);

    switch (event->action) {
        case SHORTCUT_FACTORY_RESET:
            request_factory_reset();
            break;
        case SHORTCUT_CLEAR_PAIRING:
            clear_pairing();
            break;
        case SHORTCUT_MODE:
            select_mode(event->argument);
            break;
        case SHORTCUT_CALIBRATE:
            request_calibration();
            break;
        case SHORTCUT_END_CALIBRATION:
            request_calibration_end();
            break;
        case SHORTCUT_RADIO_UPDATE:
            request_service(SERVICE_RADIO_UPDATE);
            break;
        case SHORTCUT_MAIN_UPDATE:
            request_service(SERVICE_MAIN_UPDATE);
            break;
        case SHORTCUT_POWER_OFF:
            request_service(SERVICE_POWER_OFF);
            break;
        case SHORTCUT_SLOT:
            select_slot(event->argument);
            break;
        case SHORTCUT_TURBO:
            toggle_turbo(event->argument, false);
            break;
        case SHORTCUT_EXTRA_TURBO:
            toggle_turbo(event->argument, true);
            break;
        case SHORTCUT_HOME:
            trace_log("[COMBO] HOME short press\r\n");
            break;
        case SHORTCUT_HOME_LONG:
            trace_log("[COMBO] HOME long press\r\n");
            break;
        case SHORTCUT_HOME_SLEEP:
            trace_log("[COMBO] HOME sleep\r\n");
            request_sleep();
            break;
        case SHORTCUT_MENU_HOME:
            menu_home();
            break;
        default:
            break;
    }
}

/* A completed remapping gesture becomes an edit of the current slot, a
 * notice to the host and a pulse; the rest is traced on request. */
static void on_remap(const RemapEvent *event)
{
    bool traced = (trace_flags >> 3) & 1;
    uint8_t slot = settings()->slot;
    uint8_t from = event->from, to = event->to;
    switch (event->kind) {
        case REMAP_IGNORED:
            if (traced)
                trace_output("mbx Co LocalOff s%u", from);
            return;
        case REMAP_CANDIDATE:
            if (traced)
                trace_output("mbx Co LocalCand s%u", from);
            return;
        case REMAP_HOLD:
            if (traced)
                trace_output("mbx Co LocalHold s%u %u>%u", slot, from, to);
            return;
        default:
            break;
    }

    bool stick = event->kind == REMAP_STICK;
    LocalEdit edit;
    memset(&edit, 0, sizeof edit);
    edit.operation = stick ? LOCAL_EDIT_STICK : LOCAL_EDIT_BUTTON;
    edit.slot = slot;
    edit.source = from;
    edit.target = to;
    if (traced)
        trace_output(stick ? "mbx Co LocalJoy s%u %u>d%u" : "mbx Co LocalMap s%u %u>%u", slot, from,
                     to);
    request_edit(&edit);
    notify_mapping();
    request_pulse(remap_pulse);
}

void shortcuts_step(uint32_t elapsed, const Controls *controls, SwitchPosition mode_switch)
{
    if (actions.reset_pending) {
        if (actions.reset_delay_ms > elapsed) {
            actions.reset_delay_ms -= elapsed;
        } else {
            actions.reset_delay_ms = 0;
            actions.reset_pending = false;
            request_reset(RESET_WITH_PAIRING);
        }
    }
    bool valid = controls && controls->buttons_valid;
    actions.mode_switch = valid ? mode_switch : SWITCH_UNREAD;
    static const ShortcutHandlers handlers = {on_shortcut, on_remap};
    shortcuts_update(elapsed, controls, settings()->global.local_mapping, &handlers);
}
